# Two cold comparisons sharing a cache wait for one complete reference.
puts `bash tools/cident_cache_test.sh concurrent`
# spinel: posix -- tests tools/cident.sh, a POSIX shell tool; its hundreds of forks run past the 10 s limit under MSYS2
