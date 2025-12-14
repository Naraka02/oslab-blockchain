#include <string.h>
#include <pthread.h>
#include <openssl/sha.h>
#include "block.h"
#include "node.h"
#include "account.h"
#include "protocol.h"
#include "utils.h"

int difficulty;

pthread_mutex_t block_lock;
int block_cnt = 1;
Block blocks[MAX_BLOCKS] = {
    {
        .head.version = "bc2025",
        .head.prevHash = "#",
        .head.merkleRoot = "#",
        .head.difficulty = 0,
        .head.nonce = 0,
        .body.tx_cnt = 0,
        .body.txs = {{0}}
    }
};

int check(const unsigned char *buffer, const int difficulty);

int serialize_block(const Block *block, unsigned char *buffer, size_t buffer_size) {
    if (buffer_size < sizeof(Block)) {
        return -1;
    }
    memcpy(buffer, block, sizeof(Block));
    return 0;
}

int deserialize_block(const unsigned char *buffer, Block *block) {
    memcpy(block, buffer, sizeof(Block));
    return 0;
}

void show_block(const Block *block) {
    printf(" -  version    : %s\n", block->head.version);
    printf(" -  prevHash   : %s\n", block->head.prevHash);
    printf(" -  difficulty : %d\n", block->head.difficulty);
    printf(" -  nonce      : %d\n", block->head.nonce);
    printf(" -  merkleRoot : %s\n", block->head.merkleRoot);
    printf(" -  tx_cnt     : %d\n", block->body.tx_cnt);
}

int hash_tx(const Tx *tx, unsigned char *output, size_t output_len) {
    if (output_len < SHA256_DIGEST_LENGTH) {
        return -1;
    }
    char buffer[2*PUB_SIZE+SIG_SIZE+20];
    snprintf(buffer, sizeof(buffer), "%d|%s|%s|%s|%d", tx->id, tx->from, tx->to, tx->signature, tx->value);
    SHA256((unsigned char*)buffer, strlen(buffer), output);
    return 0;
}

int merkle_tree_root(const Tx *block_txs, const int block_tx_cnt, char *output, size_t output_len) {
    if (block_tx_cnt <= 0 || block_tx_cnt > MAX_BLOCK_TXS) {
        return -1;
    }

    unsigned char empty_hash[SHA256_DIGEST_LENGTH];
    SHA256((unsigned char *)"", 0, empty_hash);

    unsigned char hashes[MAX_BLOCK_TXS][SHA256_DIGEST_LENGTH];
    for (int i = 0; i < MAX_BLOCK_TXS; ++i) {
        if (i < block_tx_cnt) {
            if (hash_tx(&block_txs[i], hashes[i], SHA256_DIGEST_LENGTH) < 0) {
                return -1;
            }
        } else {
            memcpy(hashes[i], empty_hash, SHA256_DIGEST_LENGTH);
        }
    }

    int current_cnt = MAX_BLOCK_TXS;
    while (current_cnt > 1) {
        int idx = 0;
        for (int i = 0; i < current_cnt; i += 2) {
            unsigned char buffer[2 * SHA256_DIGEST_LENGTH];
            memcpy(buffer, hashes[i], SHA256_DIGEST_LENGTH);
            memcpy(buffer + SHA256_DIGEST_LENGTH, hashes[i + 1], SHA256_DIGEST_LENGTH);
            SHA256(buffer, sizeof(buffer), hashes[idx]);
            ++idx;
        }
        current_cnt = idx;
    }
    if (base64_encode(hashes[0], SHA256_DIGEST_LENGTH, output, output_len) < 0) {
        return -1;
    }
    return 0;
}

int verify_block(const Block *block) {
    unsigned char buffer[SHA256_DIGEST_LENGTH];
    if (hash_block(block, buffer, SHA256_DIGEST_LENGTH) < 0) {
        return -1;
    }
    if (!check(buffer, block->head.difficulty)) {
        return -1;
    }
    if (block->body.tx_cnt <= 0 || block->body.tx_cnt > MAX_BLOCK_TXS) {
        return -1;
    }
    char merkle[HASH_SIZE];
    if (merkle_tree_root(block->body.txs, block->body.tx_cnt, merkle, sizeof(merkle)) < 0) {
        return -1;
    }
    if (strcmp(merkle, block->head.merkleRoot) != 0) {
        return -1;
    }
    if (block_cnt > 0) {
        unsigned char prev_hash[SHA256_DIGEST_LENGTH];
        char prev_hash_b64[HASH_SIZE];
        hash_block(&blocks[block_cnt - 1], prev_hash, SHA256_DIGEST_LENGTH);
        base64_encode(prev_hash, SHA256_DIGEST_LENGTH, prev_hash_b64, sizeof(prev_hash_b64));
        if (strcmp(prev_hash_b64, block->head.prevHash) != 0) {
            return -1;
        }
    }
    for (int i = 0; i < block->body.tx_cnt; ++i) {
        if (verify_tx_signature(&block->body.txs[i]) <= 0) {
            return -1;
        }
    }
    return 0;
}

int send_block(const Block *block) {
    Message msg;
    msg.type = BLOCK_BROADCAST;
    if (serialize_block(block, msg.content, sizeof(msg.content)) < 0) {
        return -1;
    }
    if (send_message(&msg) < 0) {
        return -1;
    }
    return 0;
}

int add_block(const Block *block) {
    if (block_cnt == MAX_BLOCKS) {
        return -1;
    }
    pthread_mutex_lock(&block_lock);
    unsigned char new_hash[SHA256_DIGEST_LENGTH];
    hash_block(block, new_hash, SHA256_DIGEST_LENGTH);
    for (int i = 0; i < block_cnt; ++i) {
        unsigned char exist_hash[SHA256_DIGEST_LENGTH];
        hash_block(&blocks[i], exist_hash, SHA256_DIGEST_LENGTH);
        if (memcmp(new_hash, exist_hash, SHA256_DIGEST_LENGTH) == 0) {
            pthread_mutex_unlock(&block_lock);
            return 0;
        }
    }
    if (verify_block(block) < 0) {
        pthread_mutex_unlock(&block_lock);
        return -1;
    }
    blocks[block_cnt++] = *block;
    for (int i = 0; i < block->body.tx_cnt; ++i) {
        eval_tx_to_account(&block->body.txs[i]);
    }
    for (int i = 0; i < block->body.tx_cnt; ++i) {
        if (strcmp(block->body.txs[i].from, COIN_BASE) == 0) {
            continue;
        }
        pthread_mutex_lock(&tx_lock);
        for (int j = 0; j < tx_cnt; ++j) {
            if (txs[j].id == block->body.txs[i].id) {
                memmove(&txs[j], &txs[j + 1], sizeof(Tx) * (tx_cnt - j - 1));
                --tx_cnt;
                break;
            }
        }
        pthread_mutex_unlock(&tx_lock);
    }
    pthread_mutex_unlock(&block_lock);
    return 0;
}

int pack_txs_to_block(Block *block) {
    snprintf(block->head.version, 10, "bc2025");
    block->head.difficulty = difficulty;
    block->body.tx_cnt = 0;

    unsigned char prev_hash[SHA256_DIGEST_LENGTH];
    pthread_mutex_lock(&block_lock);
    Block prev = blocks[block_cnt - 1];
    pthread_mutex_unlock(&block_lock);
    hash_block(&prev, prev_hash, SHA256_DIGEST_LENGTH);
    base64_encode(prev_hash, SHA256_DIGEST_LENGTH, block->head.prevHash, sizeof(block->head.prevHash));

    Tx coinbase;
    coinbase.id = rand();
    coinbase.value = 10;
    coinbase.fee = 0;
    snprintf(coinbase.from, PUB_SIZE, "%s", COIN_BASE);
    snprintf(coinbase.to, PUB_SIZE, "%s", pub_local);
    snprintf(coinbase.signature, SIG_SIZE, "%s", COIN_BASE);
    block->body.txs[block->body.tx_cnt++] = coinbase;

    pthread_mutex_lock(&tx_lock);
    int use_cnt = MAX_BLOCK_TXS - 1;
    if (tx_cnt < use_cnt) {
        use_cnt = tx_cnt;
    }
    for (int i = 0; i < use_cnt; ++i) {
        block->body.txs[block->body.tx_cnt++] = txs[i];
        block->body.txs[0].value += txs[i].fee;
    }
    pthread_mutex_unlock(&tx_lock);

    if (merkle_tree_root(block->body.txs, block->body.tx_cnt, block->head.merkleRoot, sizeof(block->head.merkleRoot)) < 0) {
        return -1;
    }
    mine_block(block);
    return 0;
}

int hash_block(const Block *block, unsigned char *output, size_t output_len) {
    if (output_len < SHA256_DIGEST_LENGTH) {
        return -1;
    }
    char buffer[2*HASH_SIZE+30];
    snprintf(buffer, sizeof(buffer), "%s|%s|%s|%d|%d", block->head.version, block->head.prevHash, block->head.merkleRoot, block->head.difficulty, block->head.nonce);
    SHA256((unsigned char*)buffer, strlen(buffer), output);
    return 0;
}

int check(const unsigned char *buffer, const int difficulty) {
    int l = (int)(difficulty/8);
    for (int i=0; i<l; ++i) {
        if (buffer[i]) {
            return 0;
        }
    }
    if ((difficulty % 8) && (buffer[l] >> (difficulty % 8))) {
        return 0;
    }
    return 1;
}

int mine_block(Block *block) {
    unsigned char buffer[SHA256_DIGEST_LENGTH];
    while (1){
        block->head.nonce = rand();
        hash_block(block, buffer, SHA256_DIGEST_LENGTH);
        if (check(buffer, block->head.difficulty)) {
            break;
        }
    }
    return 0;
}