# latexmk settings for the presentation. Run `latexmk` in this folder to build
# presentation.pdf, `latexmk -c` to delete the auxiliary files.
$pdf_mode = 1;                       # pdflatex
@default_files = ('presentation.tex');
$aux_dir = 'build';                  # .aux, .log, .nav, .toc ... go to build/
$out_dir = '.';                      # presentation.pdf stays next to presentation.tex
