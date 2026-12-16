# Jailbreak payload

These files are generated from the Evoker source by
`evoker/tools/build_all.py`. They are not hand-edited.

- `installtile.py` is the generated MicroPython installer. It allocates the
  resident image in RAM, copies in the chunks, writes the install marker, and
  calls `post_install`.
- `evoa.8xpy2`, `evob.8xpy2`, and so on are compiled MicroPython AppVars
  (`.8xpy2`). Each one contains a `DATA` bytes constant holding one chunk of the
  resident image. The Python installer imports each module and copies the bytes
  into the allocated resident.
- `installer/install.py` stages these files as RAM type-15 variables, runs
  `evosetup`, saves the snapshot, and removes the staging variables.

To rebuild them from source, run `python3 evoker/tools/build_all.py` from the
repository root. The build also copies the generated modules and installer here.
