if [[ ! -d "libgit2-1.9.7" ]]; then
    wget https://github.com/libgit2/libgit2/archive/refs/tags/v1.9.7.tar.gz
    tar -xzf v1.9.7.tar.gz
    rm -f v1.9.7.tar.gz
fi
cd "libgit2-1.9.7"
if [[ -e "build" ]]; then
    rm -rf build
fi
mkdir build
cd build
cmake -DBUILD_SHARED_LIBS=OFF -DCMAKE_BUILD_TYPE=Release -DREGEX_BACKEND=builtin ..
cmake --build . --parallel $(nproc)
