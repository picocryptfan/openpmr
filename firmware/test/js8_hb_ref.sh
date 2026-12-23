#!/bin/sh
# Builds test/js8_hb_ref.cpp against JS8Call's own varicode.cpp and decodedtext.cpp (Qt 6 Core on the host) into
# $1, then writes the reference tables test_js8 and test_js8_words read. Run from the firmware folder: test/js8_hb_ref.sh SCRATCH_DIR
set -e
O=${1:?scratch folder}
J=third_party/js8call
mkdir -p "$O"
/usr/lib/qt6/moc -I$J $J/varicode.h -o "$O/moc_varicode.cpp"
g++ -std=c++17 -O1 -fPIC -w -I$J -I$J/vendor $(pkg-config --cflags Qt6Core) -o "$O/js8_hb_ref" test/js8_hb_ref.cpp \
    $J/varicode.cpp $J/jsc.cpp $J/jsc_list.cpp $J/jsc_map.cpp $J/decodedtext.cpp "$O/moc_varicode.cpp" $(pkg-config --libs Qt6Core)
"$O/js8_hb_ref" < test/data/js8_hb_forms.txt > test/data/js8_hb_ref.txt
"$O/js8_hb_ref" < test/data/js8_corpus.txt > test/data/js8_corpus_ref.txt
# the radio's own frames of the corpus, with its own word list, read by JS8Call: Normal, then Fast
make -s build/test_js8_words
./build/test_js8_words build 0 test/data/js8_corpus.txt | "$O/js8_hb_ref" 0 > test/data/js8_radio_ref.txt
./build/test_js8_words build 1 test/data/js8_corpus.txt | "$O/js8_hb_ref" 1 > test/data/js8_radio_ref_fast.txt
