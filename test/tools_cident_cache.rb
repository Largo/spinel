# A cached reference follows edits, additions, removals and required data
# in the current corpus, while an unchanged corpus reuses the build.
puts `bash tools/cident_cache_test.sh corpus`
# spinel: posix -- tests tools/cident.sh, a POSIX shell tool; its hundreds of forks run past the 10 s limit under MSYS2
