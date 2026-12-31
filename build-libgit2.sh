libgit2_version="1.9.7"

if [[ ! -d "libgit2" ]]; then
    wget https://github.com/libgit2/libgit2/archive/refs/tags/v${libgit2_version}.tar.gz
    tar -xzf v${libgit2_version}.tar.gz
    rm -f v${libgit2_version}.tar.gz
    mv "libgit2-${libgit2_version}" libgit2
fi
cd libgit2
if [[ -e "build" ]]; then
    rm -rf build
fi
mkdir build
cd build
cmake -DBUILD_SHARED_LIBS=OFF -DCMAKE_BUILD_TYPE=Release \
    -DREGEX_BACKEND=builtin -DBUILD_TESTS=off ..
cmake --build . --parallel $(nproc)
