# Dockerfile for oss-scanner
FROM debian:bookworm
ENV DEBIAN_FRONTEND=noninteractive \
    CC=clang \
    CXX=clang++ \
    CFLAGS="-g -Wall -fno-omit-frame-pointer" \
    CXXFLAGS="-g -Wall -fno-omit-frame-pointer"
RUN apt-get update && apt-get install -y --no-install-recommends \
      ca-certificates build-essential clang git pkg-config \
      tcl bison libxslt1-dev libgnutls28-dev libreadline-dev \
      libwrap0-dev libicu-dev libstemmer-dev automake libtool xsltproc docbook-xml docbook-xsl \
    && rm -rf /var/lib/apt/lists/*

# Keep YAZ's sources and build available for offline investigation.
RUN git clone --depth 1 --recurse-submodules https://github.com/indexdata/yaz.git /opt/yaz \
    && cd /opt/yaz && ./buildconf.sh \
    && ./configure --disable-shared --with-stemmer \
    && make -j"$(nproc)"

COPY . /src
WORKDIR /src

RUN git submodule update --init --recursive \
    && ./buildconf.sh \
    && ./configure --with-yaz=/opt/yaz --disable-shared \
    && make -j"$(nproc)"
RUN make check || echo "WARNING: make check reported failures"
