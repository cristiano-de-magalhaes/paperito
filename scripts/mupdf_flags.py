# Gives the application the same MuPDF feature switches the library is built with.
Import("env")
flags = [l.strip() for l in open(env.subst("$PROJECT_DIR/lib/mupdf/flags.txt"))]
env.Append(CPPDEFINES=[tuple(f[2:].split("=", 1)) if "=" in f else f[2:] for f in flags if f.startswith(("-DFZ_", "-DTOFU"))])
