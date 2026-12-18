libgit2_version="1.9.7"

if [[ ! -d "libgit2-${libgit2_version}" ]]; then
    wget https://github.com/libgit2/libgit2/archive/refs/tags/v${libgit2_version}.tar.gz
    tar -xzf v${libgit2_version}.tar.gz
    rm -f v${libgit2_version}.tar.gz
fi
mv "libgit2-${libgit2_version}" libgit2
cd libgit2
if [[ -e "build" ]]; then
    rm -rf build
fi
mkdir build
cd build
cmake ..
cmake --build . --parallel $(nproc)
