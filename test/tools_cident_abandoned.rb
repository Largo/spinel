# A comparison killed with SIGKILL leaves no lock that blocks the next one.
puts `bash tools/cident_cache_test.sh abandoned`
# spinel: posix -- tests tools/cident.sh, a POSIX shell tool; its hundreds of forks run past the 10 s limit under MSYS2
