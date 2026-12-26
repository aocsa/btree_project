btree-project-cmake
==========================
This project is a C++ template project with cmake.


Requirements
-------------
The basic requirements for this example is a anaconda enviroment:


## Installation on LINUX/UNIX Systems

Download miniconda from

https://docs.conda.io/en/latest/miniconda.html

```
chmod +x Miniconda3-latest-Linux-x86_64.sh
bash Miniconda3-latest-Linux-x86_64.sh
source activate base
```

## Installation the following packages

```
conda install -c anaconda cmake
conda install -c conda-forge gtest
conda install -c conda-forge gmock
conda install -c hi2p-perim fmt
```

Note for osx:
` brew install fmt`


Build process
-------------
```
./conda/recipes/utecdf/build.sh
```

run gtest:
```
./btree-gtest
```

or 

```
cd /my_project_path/
mkdir build
cd build
cmake ..
make all
```


Benchmark
-------------
`btree-find-bench` compares `find` in the in-memory B-tree
(`src/utec/memory/btree.h`) with a frozen copy of its original version
(`benchmarks/baseline_btree.h`). With the environment from
the requirements above active, run from the project root:

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --target btree-find-bench --verbose
./build/btree-find-bench
```

It is not part of `make all` or `ctest`, so it must be built by name.

Each row reports the median time per lookup for both versions. The ratio is
baseline time / current time: above 1 means the current version is faster, below
1 means it is slower. A nonzero exit means the lookup results differed from each
other or from the expected hit count.

When publishing results, record the CPU model and the full compile flags (shown
by `--verbose`) next to the output.
