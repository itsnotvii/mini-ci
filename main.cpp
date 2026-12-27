#include <sched.h>
#include <unistd.h>
#include <cstdio>

int main() {
    // Give this process its own private hostname
    if (unshare(CLONE_NEWUTS) == -1) {
        perror("unshare");
        return 1;
    }
    if (sethostname("container", 9) == -1) {
        perror("sethostname");
        return 1;
    }

    // Replace this program with a shell
    execlp("bash", "bash", nullptr);
    perror("execlp");
    return 1;
}