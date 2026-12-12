# PlatformIO extra script: put ld/ first on the linker search path so our
# patched sections.ld (GDMA code in IRAM, see the comment in it) is used
# instead of the framework's copy.
Import("env")
env.Prepend(LIBPATH=[env.subst("$PROJECT_DIR/ld")])
