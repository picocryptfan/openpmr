// The reference for test_js8's heartbeat checks: JS8Call's own Varicode::buildMessageFrames and DecodedText,
// built on the host with Qt 5 from the submodule (third_party/js8call). Reads texts, one a line; prints for each
// "text<TAB>frame/bits<TAB>frame/bits...<TAB>|<TAB>JS8Call's message() of each frame, joined by <TAB>".
// With an argument, a submode (Varicode's number), it only decodes: each line is "text<TAB>frame/bits..." as
// test_js8_words build prints the radio's frames, and gets the same end.
// mycall K1ABC, grid FN20, no selected call, Normal submode. Build and run: test/js8_hb_ref.sh
#include <cstdio>
#include <iostream>
#include <string>
#include "varicode.h"
#include "decodedtext.h"
int main(int argc, char **argv)
{
    std::string s;
    while (argc > 1 && std::getline(std::cin, s)) {
        QStringList f = QString::fromStdString(s).split('\t');
        QString shown;
        for (int i = 1; i < f.size(); i++) shown += "\t" + DecodedText(f[i].left(12), f[i].mid(13).toInt(), atoi(argv[1])).message();
        std::printf("%s\t|%s\n", s.c_str(), shown.toStdString().c_str());
    }
    while (std::getline(std::cin, s)) {
        QString text = QString::fromStdString(s).toUpper();
        auto frames = Varicode::buildMessageFrames("K1ABC", "FN20", "", text, false, false, Varicode::JS8CallNormal);
        QString out = QString::fromStdString(s);
        QString shown;
        for (auto const &f : frames) {
            out += QString("\t%1/%2").arg(f.first).arg(f.second);
            DecodedText d(f.first, f.second, Varicode::JS8CallNormal);
            shown += "\t" + d.message();
        }
        std::printf("%s\t|%s\n", out.toStdString().c_str(), shown.toStdString().c_str());
    }
    return 0;
}
