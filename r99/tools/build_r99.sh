#!/usr/bin/env bash
# build_r99.sh - build R99.EXE on Linux, for checking make_R99_SBC.ps1's build
#
#   r99/tools/build_r99.sh -b HOSTBIN [-o OUTDIR]
#
#   -b  folder with the host smallcp, r99 and link99 (3.10.4 or later),
#       built from source by SmallC99-TMS99105-Native-C-Compiler's
#       tools/build_smallc99.sh (they land in its tools/hostbuild/bin)
#   -o  build folder (default r99/build_lnx)
#
# Repeats make_R99_SBC.ps1's compile, assemble and link steps, reading its
# module lists so the two stay in step.  It does not repeat that script's
# source audits, DREL dump or deploy step.
set -eu
here=$(cd "$(dirname "$0")" && pwd)
r99=$(cd "$here/.." && pwd)
bin="" out="$r99/build_lnx"
while [ $# -gt 0 ]; do
  case "$1" in
    -b) bin=$(cd "$2" && pwd); shift 2 ;;
    -o) out=$2; shift 2 ;;
    *) echo "usage: $0 -b HOSTBIN [-o OUTDIR]"; exit 2 ;;
  esac
done
[ -n "$bin" ] || { echo "usage: $0 -b HOSTBIN [-o OUTDIR]"; exit 2; }
for t in smallcp r99 link99; do [ -x "$bin/$t" ] || { echo "*** no $bin/$t"; exit 1; }; done

ps1="$r99/make_R99_SBC.ps1"
list() {   # the names in one of make_R99_SBC.ps1's @( ... ) lists
  awk -v v="\$$1" '$1 == v && $2 == "=" {on = 1; next} on && /^\)/ {exit}
                   on {sub(/#.*/, ""); gsub(/[",[:space:]]/, ""); if ($0 != "") print}' "$ps1"
}
main=$(sed -n 's/^\$MainModule *= *"\(.*\)"/\1/p' "$ps1")
modules=$(list Modules); runtime=$(list RuntimeModules); support=$(list RuntimeSupport)
asmmods=$(list AsmModules); overlays=$(list OverlayModules); markers=$(list MarkerModules)
libs=$(list Libraries)
[ -n "$main" ] && [ -n "$modules" ] && [ -n "$overlays" ] || { echo "*** cannot read $ps1"; exit 1; }

# ---- stage: Include, then Lib, then src and src/overlays (src wins) -----
rm -rf "$out"; mkdir -p "$out"; cd "$out"
cp "$r99"/Include/* . ; cp "$r99"/lib/* . ; cp "$r99"/src/*.* . ; cp "$r99"/src/overlays/* . ; cp "$r99/OVLMAP.TXT" .
for f in ./*.c ./*.C ./*.h ./*.H ./*.A99 ./*.TXT; do [ -f "$f" ] && sed -i 's/\r$//' "$f"; done
# OVL_IO: IOOPEN.C as a COLD overlay page, as make_R99_SBC.ps1 writes it
{ printf '#asm\n\tAORG 09000H\n#endasm\n'; cat IOOPEN.C; } > OVL_IO.C
# Windows file names are case-blind: give every file its upper-case and
# lower-case spellings, and NAME.c for smallcp
for f in *; do
  for v in "$(echo "$f" | tr a-z A-Z)" "$(echo "$f" | tr A-Z a-z)"; do
    [ -e "$v" ] || ln -s "$f" "$v"
  done
done
for f in *.C; do [ -e "${f%.C}.c" ] || ln -s "$f" "${f%.C}.c"; done

compile() {   # name [smallcp options]
  n=$1; shift
  "$bin/smallcp" "$@" "$n" > "$n.CLOG" 2>&1 || true
  grep -q "Errors:[[:space:]]*0" "$n.CLOG" || { echo "*** compile $n"; tail -20 "$n.CLOG"; exit 1; }
  [ -f "$n.A99" ] || { for a in *.A99; do [ "$(echo "$a" | tr a-z A-Z)" = "$(echo "$n.A99" | tr a-z A-Z)" ] && mv -f "$a" "$n.A99"; done; }
}
echo "== compile"
compile "$main" -C
for n in $modules $overlays; do compile "$n" -C -M; done
for n in $runtime; do
  if [ "$n" = IOSEEK ]; then compile "$n" -C -M -DASMVER; else compile "$n" -C -M; fi
done

echo "== assemble"
for n in $main $modules $runtime $asmmods $overlays $markers; do
  ln -sf "$n.A99" "C:$n.A99"                 # r99 names its files DRIVE:NAME
  "$bin/r99" "$n" SCHCLC > "$n.ALOG" 2>&1 || true
  rm -f "C:$n.A99"
  for x in R99 L99; do [ -f "C:$n.$x" ] && mv -f "C:$n.$x" "$n.$x"; done
  grep -q "No error(s)" "$n.ALOG" || { echo "*** assemble $n"; tail -20 "$n.ALOG"; exit 1; }
done

echo "== link"
set -- $support
objs="$main.R99"
for n in $modules; do objs="$objs $n.R99"; done
objs="$objs $1"
for n in $runtime; do objs="$objs $n.R99"; done
objs="$objs $2"
for n in $asmmods; do objs="$objs $n.R99"; done
objs="$objs $libs"
for n in $overlays $markers; do objs="$objs $n.R99"; done
rm -f R99.EXE
"$bin/link99" -O1000 -S -M -YOVLMAP.TXT R99.EXE $objs > LINK.LOG 2>&1 || true
if grep -qiE '^\s*-\s*(Unresolved|Error):|^\s*\*{3}\s*FATAL' LINK.LOG || [ ! -s R99.EXE ]; then
  echo "*** link"; grep -iE 'Unresolved|Error:|FATAL' LINK.LOG | head -20; exit 1
fi
echo "built $out/R99.EXE ($(wc -c < R99.EXE) bytes)"
