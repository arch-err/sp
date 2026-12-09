set shell := ["bash", "-euo", "pipefail", "-c"]

build:
    mkdir -p build
    python3 tools/embed.py assets/avatar.png build/avatar.h
    cc -std=c17 -O2 -g -Wall -Wextra -Wpedantic -Werror -D_FORTIFY_SOURCE=3 -fstack-protector-strong -fPIE -Ibuild $(pkg-config --cflags libpng freetype2 fontconfig) src/main.c src/ui.c src/graphics.c src/status.c src/metrics.c -o build/sp -pie -Wl,-z,relro,-z,now $(pkg-config --libs libpng freetype2 fontconfig) -lm
    cc -std=c17 -O2 -g -Wall -Wextra -Wpedantic -Werror -D_FORTIFY_SOURCE=3 -fstack-protector-strong -fPIE src/auth.c -o build/sp-auth -pie -Wl,-z,relro,-z,now $(pkg-config --cflags --libs pam)

run: build
    ./build/sp

lock: build
    ./build/sp --lock

test: build
    python3 tests/run.py
