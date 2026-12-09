# latexmk settings for the report. Run `latexmk` in this folder to build main.pdf,
# `latexmk -c` to delete the auxiliary files.
$pdf_mode = 1;                 # pdflatex
@default_files = ('main.tex');
$aux_dir = 'build';            # .aux, .log, .bbl ... go to build/
$out_dir = '.';                # main.pdf stays next to main.tex
