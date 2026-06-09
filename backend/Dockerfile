# ================================
# Stage 1: Build
# ================================
FROM ubuntu:22.04 AS builder

# 避免交互式提示
ENV DEBIAN_FRONTEND=noninteractive

# 安装构建工具
RUN apt-get update && apt-get install -y \
    build-essential \
    cmake \
    g++ \
    libsqlite3-dev \
    pkg-config \
    && rm -rf /var/lib/apt/lists/*

# 设置工作目录
WORKDIR /app

# 复制源代码
COPY . .

# 构建（默认启用 SQLite）
RUN mkdir -p build && cd build \
    && cmake -DCMAKE_BUILD_TYPE=Release -DHCS_USE_SQLITE=ON .. \
    && make -j$(nproc)

# ================================
# Stage 2: Runtime
# ================================
FROM ubuntu:22.04 AS runtime

# 安装运行时依赖
RUN apt-get update && apt-get install -y \
    curl \
    libsqlite3-0 \
    && rm -rf /var/lib/apt/lists/*

# 创建非 root 用户
RUN useradd -m -s /bin/bash appuser

# 设置工作目录
WORKDIR /app

# 从构建阶段复制可执行文件
COPY --from=builder /app/build/server /app/server

# 创建数据目录
RUN mkdir -p /app/data/stats

# 更改所有权
RUN chown -R appuser:appuser /app

# 数据卷：持久化数据目录
VOLUME ["/app/data"]

# 切换用户
USER appuser

# 环境变量配置（可覆盖）
ENV HCS_HOST=0.0.0.0 \
    HCS_PORT=8080 \
    HCS_THREADS=0 \
    HCS_ENABLE_PERSISTENCE=true \
    HCS_STORAGE_BACKEND=sqlite \
    HCS_RETENTION_DAYS=7 \
    HCS_SNAPSHOT_INTERVAL=60 \
    HCS_DATA_PATH=/app/data/stats

# 暴露端口
EXPOSE 8080

# 健康检查
HEALTHCHECK --interval=30s --timeout=10s --start-period=5s --retries=3 \
    CMD curl -f http://localhost:8080/api/status || exit 1

# 启动命令
CMD ["./server"]
