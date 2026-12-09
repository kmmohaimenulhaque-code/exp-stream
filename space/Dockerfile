# Berkelium Chess (Stockfish derivative), GPLv3.
# Corresponding source: official Stockfish at the pinned commit below,
# plus rebrand.patch in this repo (applied during build).
FROM debian:bookworm-slim AS build
ARG STOCKFISH_COMMIT=feb944e2d7a5549e46a7fa741422e2729b4be706
RUN apt-get update && apt-get install -y --no-install-recommends \
      git g++ make ca-certificates curl && rm -rf /var/lib/apt/lists/*
RUN git clone https://github.com/official-stockfish/Stockfish.git /sf \
 && cd /sf && git checkout ${STOCKFISH_COMMIT}
COPY rebrand.patch /tmp/rebrand.patch
RUN cd /sf && git apply /tmp/rebrand.patch
# Portable ARCH: HF free CPU may not have AVX-512. profile-build = PGO +
# embedded NNUE net. -j2 matches free CPU cores.
RUN cd /sf/src && make -j2 profile-build ARCH=x86-64-avx2 && strip stockfish

FROM python:3.12-slim
RUN pip install --no-cache-dir python-chess==1.11.2
RUN useradd -m -u 1000 user
COPY --from=build /sf/src/stockfish /app/stockfish
COPY --from=build /sf/Copying.txt /app/LICENSE-stockfish-GPLv3.txt
COPY --from=build /sf/AUTHORS /app/AUTHORS-stockfish
COPY app.py /app/app.py
USER user
ENV ENGINE_PATH=/app/stockfish PORT=7860
EXPOSE 7860
CMD ["python", "/app/app.py"]
