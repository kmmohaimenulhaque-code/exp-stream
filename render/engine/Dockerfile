# Berkelium Chess (Stockfish derivative), GPLv3.
# Corresponding source: official Stockfish at the pinned commit below,
# plus rebrand.patch in this repo (applied during build).
FROM debian:bookworm-slim AS build
ARG STOCKFISH_COMMIT=feb944e2d7a5549e46a7fa741422e2729b4be706
RUN apt-get update && apt-get install -y --no-install-recommends \
      git g++ make ca-certificates && rm -rf /var/lib/apt/lists/*
RUN git clone https://github.com/official-stockfish/Stockfish.git /sf \
 && cd /sf && git checkout ${STOCKFISH_COMMIT}
COPY rebrand.patch /tmp/rebrand.patch
RUN cd /sf && git apply /tmp/rebrand.patch
# Portable AVX2, embedded big NNUE net, PGO profile build.
RUN cd /sf/src && make -j4 profile-build ARCH=x86-64-avx2 && strip stockfish

FROM python:3.12-slim
COPY --from=build /sf/src/stockfish /app/stockfish
COPY --from=build /sf/Copying.txt /app/LICENSE-stockfish-GPLv3.txt
COPY --from=build /sf/AUTHORS /app/AUTHORS-stockfish
COPY server.py /app/server.py
ENV ENGINE_PATH=/app/stockfish
CMD ["python", "/app/server.py"]
