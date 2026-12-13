#!/bin/sh
set -eu
out=$(mktemp -d)
trap 'rm -f "$out"/test_* "$out"/*.o; rmdir "$out"' EXIT
for test in patch_engine osd preferences presentation present_core; do
    extra=""
    if [ "$test" = preferences ]; then extra="src/database.c src/patch_engine.c"; fi
    gcc -std=gnu11 -O1 -Wall -Wextra -Werror -Iinclude "src/$test.c" $extra "tests/test_$test.c" -o "$out/test_$test"
    "$out/test_$test"
done
for file in $(sed -n 's/^OBJS = //p' Makefile | sed 's/\.o/.c/g'); do
    gcc -std=gnu11 -O1 -Wall -Wextra -Werror -Wno-pointer-to-int-cast -Wno-int-to-pointer-cast -DPOPSWIDE_HOST_TEST -Iinclude -Itests -c "$file" -o "$out/$(basename "$file").o"
done
echo "All runtime objects compiled against host stubs"
python3 -B -m unittest discover -s tests -p test_ecosystem.py