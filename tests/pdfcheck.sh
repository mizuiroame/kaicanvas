#!/bin/sh
# Reads the PDF test_pdf.c leaves in $1 with three other programs: qpdf checks its
# structure, poppler its font and text, MuPDF draws it; then poppler's drawing is
# compared with the PNG the CPU draws of the same page (pdfcompare.py).
set -e
dir="$1"
pdf="$dir/sample.pdf"
qpdf --check "$pdf"
pdfinfo "$pdf"
pdffonts "$pdf" | tee "$dir/fonts.txt"
grep -q "KAICVS+NotoSans-Regular *CID TrueType *Identity-H *yes *yes *yes" "$dir/fonts.txt"
pdftotext "$pdf" "$dir/text.txt"
grep -q "Hola mundo" "$dir/text.txt"
grep -q "Ondas: λ = v / f, é" "$dir/text.txt"
# Debian's MuPDF is built without colour management and says so on every run: not about the file.
mutool draw -q -r 144 -o "$dir/mupdf.png" "$pdf" 2>&1 | grep -v "ICC support is not available" | tee "$dir/mupdf.log"
test ! -s "$dir/mupdf.log" && test -s "$dir/mupdf.png"
pdftoppm -r 144 -singlefile "$pdf" "$dir/poppler"
python3 "$(dirname "$0")/pdfcompare.py" "$dir/poppler.ppm" "$dir/sample.png"
# The brushes (test_brush.c): the pencil's grain and the soft brush's edge are approximated there (pdf_private.h).
pdftoppm -r 144 -singlefile "$dir/brushes.pdf" "$dir/brushes"
python3 "$(dirname "$0")/pdfcompare.py" "$dir/brushes.ppm" "$dir/brushes.png"
# Pages of sizes of one's own (test_pagesize.c): a tall one on cells of 17 px, a narrow one on a grid.
for page in sized_cells sized_grid; do
    qpdf --check "$dir/$page.pdf"
    pdftoppm -r 144 -singlefile "$dir/$page.pdf" "$dir/$page"
    python3 "$(dirname "$0")/pdfcompare.py" "$dir/$page.ppm" "$dir/$page.png"
done
echo "pdfcheck: all good"
