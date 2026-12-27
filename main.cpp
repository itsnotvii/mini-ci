#include <sched.h>
#include <unistd.h>
#include <cstdio>
#include <sys/wait.h>
#include <sys/mount.h>

int main() {
    // Give this process its own hostname, process IDs, and mounts
    if (unshare(CLONE_NEWUTS | CLONE_NEWPID | CLONE_NEWNS) == -1) {
        perror("unshare");
        return 1;
    }

    pid_t pid = fork();
    if (pid == -1) {
        perror("fork");
        return 1;
    }
    if (pid > 0) {
        // Parent: wait for the container to finish
        waitpid(pid, nullptr, 0);
        return 0;
    }

    // Everything below here runs in the child
    if (sethostname("container", 9) == -1) {
        perror("sethostname");
        return 1;
    }

    // Keep our mounts from leaking out to the VM
    if (mount(nullptr, "/", nullptr, MS_REC | MS_PRIVATE, nullptr) == -1) {
        perror("mount private");
        return 1;
    }

   // Mount a fresh /proc that only sees our processes
    if (mount("proc", "/proc", "proc", 0, nullptr) == -1) {
        perror("mount proc");
        return 1;
    }

    // Replace this program with a shell
    execlp("bash", "bash", nullptr);
    perror("execlp");
    return 1;
}