#include <string.h>
#include <pthread.h>
#include "account.h"
#include "tx.h"
#include "protocol.h"
#include "node.h"
#include "utils.h"

pthread_mutex_t account_lock;
int account_cnt;
Account accounts[MAX_ACCOUNTS];

int serialize_account(const Account *account, unsigned char *buffer, size_t buffer_size) {
    if (buffer_size < sizeof(Account)) {
        return -1;
    }
    memcpy(buffer, account, sizeof(Account));
    return 0;
}

int deserialize_account(const unsigned char *buffer, Account *account) {
    memcpy(account, buffer, sizeof(Account));
    return 0;
}

void show_account(Account *account) {
    printf(" -  [%s]:%d\n", account->pub, account->balance);
}

int eval_tx_to_account(const Tx *tx) {
    pthread_mutex_lock(&account_lock);

    int from_idx = -1, to_idx = -1;
    for (int i = 0; i < account_cnt; ++i) {
        if (strcmp(accounts[i].pub, tx->from) == 0) {
            from_idx = i;
        }
        if (strcmp(accounts[i].pub, tx->to) == 0) {
            to_idx = i;
        }
    }

    if (strcmp(tx->from, COIN_BASE) != 0) {
        if (from_idx == -1) {
            if (account_cnt == MAX_ACCOUNTS) {
                pthread_mutex_unlock(&account_lock);
                return -1;
            }
            from_idx = account_cnt++;
            snprintf(accounts[from_idx].pub, PUB_SIZE, "%s", tx->from);
            accounts[from_idx].balance = 0;
        }
        int cost = tx->value + tx->fee;
        if (accounts[from_idx].balance < cost) {
            pthread_mutex_unlock(&account_lock);
            return -1;
        }
        accounts[from_idx].balance -= cost;
    }

    if (to_idx == -1) {
        if (account_cnt == MAX_ACCOUNTS) {
            pthread_mutex_unlock(&account_lock);
            return -1;
        }
        to_idx = account_cnt++;
        snprintf(accounts[to_idx].pub, PUB_SIZE, "%s", tx->to);
        accounts[to_idx].balance = 0;
    }
    accounts[to_idx].balance += tx->value;

    pthread_mutex_unlock(&account_lock);
    return 0;
}