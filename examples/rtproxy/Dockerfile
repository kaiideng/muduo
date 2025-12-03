# Dockerfile for RtProxyServer

FROM ubuntu:20.04

# 设置时区
ENV TZ=Asia/Shanghai
RUN ln -snf /usr/share/zoneinfo/$TZ /etc/localtime && echo $TZ > /etc/timezone

# 安装依赖
RUN apt-get update && apt-get install -y \
    build-essential \
    cmake \
    pkg-config \
    libjsoncpp-dev \
    git \
    && rm -rf /var/lib/apt/lists/*

# 克隆muduo库
RUN git clone https://github.com/chenshuo/muduo.git /tmp/muduo

# 编译和安装muduo
RUN cd /tmp/muduo && \
    mkdir -p build && \
    cd build && \
    cmake .. && \
    make -j$(nproc) && \
    make install && \
    cd / && \
    rm -rf /tmp/muduo

# 设置环境变量
ENV PKG_CONFIG_PATH=/usr/local/lib/pkgconfig:$PKG_CONFIG_PATH
ENV LD_LIBRARY_PATH=/usr/local/lib:$LD_LIBRARY_PATH

# 创建工作目录
WORKDIR /app

# 复制源代码
COPY . /app

# 编译RtProxyServer
RUN mkdir -p build && \
    cd build && \
    cmake .. && \
    make -j$(nproc) && \
    make install

# 暴露端口
EXPOSE 8888

# 启动服务器
CMD ["rtproxy"]
