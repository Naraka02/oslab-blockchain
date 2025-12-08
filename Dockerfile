FROM ubuntu:22.04

COPY sources.list /etc/apt/

RUN apt-get update \
    && apt-get -y upgrade \
    && apt-get install -y build-essential \
    && apt-get install -y libnanomsg-dev \
    && apt-get install -y libssl-dev \
    && apt-get install -y python3 \
    && apt-get install -y gcc-multilib \
    && apt-get install -y git gdb

WORKDIR /workdir
COPY . /workdir

# ENTRYPOINT ["grade/grade-week1-oj"]

# WORKDIR ${ENVPATH}/CrossNet_dev 
# RUN python3 -m pip install -i https://mirror.nju.edu.cn/pypi/web/simple -r requirements.txt /
