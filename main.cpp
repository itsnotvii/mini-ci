#include <sched.h>
#include <unistd.h>
#include <cstdio>
#include <sys/wait.h>
#include <sys/mount.h>
#include <sys/syscall.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <string>

// Write a value into one of the kernel's cgroup files
bool write_file(const std::string& path, const std::string& value) {
    int fd = open(path.c_str(), O_WRONLY);
    if (fd == -1) {
        perror(path.c_str());
        return false;
    }
    bool ok = write(fd, value.c_str(), value.size()) == (ssize_t)value.size();
    if (!ok) perror(path.c_str());
    close(fd);
    return ok;
}

int main(int argc, char* argv[]) {

    // Optional: -w <folder> shares a folder with the container as /work
    const char* workspace = nullptr;
    int cmd = 1;
    if (argc > 2 && std::string(argv[1]) == "-w") {
        workspace = argv[2];
        cmd = 3;
    }
    if (argc <= cmd) {
        fprintf(stderr, "usage: %s [-w folder] <command> [args...]\n", argv[0]);
        return 1;
    }
    
    // Give this process its own hostname, process IDs, and mounts
    if (unshare(CLONE_NEWUTS | CLONE_NEWPID) == -1) {
        perror("unshare");
        return 1;
    }

    // Create a cgroup: a folder whose files hold this container's limits
    const std::string base = "/sys/fs/cgroup";
    const std::string cg = base + "/mini-" + std::to_string(getpid());
    if (!write_file(base + "/cgroup.subtree_control", "+cpu +memory +pids"))
    return 1;
    if (mkdir(cg.c_str(), 0755) == -1) {
        perror("mkdir cgroup");
        return 1;
    }
    if (!write_file(cg + "/memory.max", "512M") || 
        !write_file(cg + "/cpu.max", "50000 100000") ||
        !write_file(cg + "/pids.max", "64")) {
        rmdir(cg.c_str());
        return 1;
    
    }

    pid_t pid = fork();
    if (pid == -1) {
        perror("fork");
        return 1;
    }

    if (pid > 0) {
        // Parent: wait, then exit with the same code as the command
        int status = 0;
        if (waitpid(pid, &status, 0) == -1) {
            perror("waitpid");
            return 1;
        }
        if (rmdir(cg.c_str()) == -1) perror("rmdir cgroup");
        if (WIFEXITED(status)) return WEXITSTATUS(status);
        if (WIFSIGNALED(status)) return 128 + WTERMSIG(status);
        return 1;
    }

    // Join the cgroup ("0" means "me") while /sys is still visible
    if (!write_file(cg + "/cgroup.procs", "0")) return 1;

    // Give only the child its own mounts
    if (unshare(CLONE_NEWNS) == -1) {
        perror("unshare mounts");
        return 1;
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

    // Put a throwaway writable layer, kept in memory, on top of Alpine
    if (mount("tmpfs", "/mnt", "tmpfs", 0, nullptr) == -1) {
        perror("mount tmpfs");
        return 1;
    }
    if (mkdir("/mnt/upper", 0755) == -1 ||
        mkdir("/mnt/work", 0755) == -1 ||
        mkdir("/mnt/root", 0755) == -1) {
        perror("mkdir overlay");
        return 1;
    }
    const char* layers =
        "lowerdir=/home/ubuntu/rootfs,upperdir=/mnt/upper,workdir=/mnt/work";
    const char* root = "/mnt/root";
    if (mount("overlay", root, "overlay", 0, layers) == -1) {
        perror("mount overlay");
        return 1;
    }

    // Share the workspace, so files made in one step reach the next
    if (workspace) {
        if (mkdir("/mnt/root/work", 0755) == -1) {
            perror("mkdir work");
            return 1;
        }
        if (mount(workspace, "/mnt/root/work", nullptr, MS_BIND, nullptr) == -1) {
            perror("mount workspace");
            return 1;
        }
    }
    
    if (chdir(root) == -1) {
        perror("chdir root");
        return 1;
    }
    if (syscall(SYS_pivot_root, ".", ".") == -1) {
        perror("pivot_root");
        return 1;
    }

    // Let go of the VM's old filesystem
    if (umount2(".", MNT_DETACH) == -1) {
        perror ("umount old root");
        return 1;
    }
    if (chdir(workspace ? "/work" : "/") == -1) {
        perror("chdir /");
        return 1;
    }

   // Mount a fresh /proc that only sees our processes
    if (mount("proc", "/proc", "proc", 0, nullptr) == -1) {
        perror("mount proc");
        return 1;
    }

    // Replace this program with a shell
    execvp(argv[cmd], &argv[cmd]);    
    perror("execvp");
    return 127;
}