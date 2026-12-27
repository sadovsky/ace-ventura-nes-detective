// The part that needs speed. The `detective` script calls it; see README.md.
#include "passwords.h"
#include "replay.h"
#include "scan.h"

int main(int argc, char** argv) {
    string command = argc > 1 ? argv[1] : "";
    int result = 2;
    if (command == "scan") result = scan_main(argc - 2, argv + 2);
    if (command == "quiet") result = quiet_main(argc - 2, argv + 2);
    if (command == "replay") result = replay_main(argc - 2, argv + 2);
    if (command == "trace") result = trace_main(argc - 2, argv + 2);
    if (command == "passwords") result = passwords_main(argc - 2, argv + 2);
    if (result == 2) {
        fprintf(stderr,
                "scan JOB FRAMES SEED OUT.jsonl PADS_DIR\n"
                "quiet JOB FRAMES OUT.txt\n"
                "replay JOB PADS zero|pattern PICTURE.pgm|- [RAM address ...]\n"
                "trace JOB PADS zero|pattern LINES\n"
                "passwords JOB ENTRIES FRAMES SEED OUT.txt\n");
    }
    return result;
}
