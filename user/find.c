#include "kernel/types.h"
#include "kernel/stat.h"
#include "user/user.h"
#include "kernel/fs.h"

// Get filename from path
char* fmtname(char *path) {
    char *p;

    // Walk backwards to the last '/'
    for (p = path + strlen(path); p >= path && *p != '/'; p--)
        ;
    p++;  // now points to filename

    return p;
}

void find(char *path, char *target) {
    struct stat st;
    struct dirent de;
    int fd;
    char buf[512], *p;

    if (stat(path, &st) < 0) {
        fprintf(2, "find: cannot stat %s\n", path);
        return;
    }

    if (st.type == T_FILE) {
        if (strcmp(fmtname(path), target) == 0) {
            printf("%s\n", path);   // print full path
        }
        return;
    }

    if (st.type == T_DIR) {
        if ((fd = open(path, 0)) < 0) {
            fprintf(2, "find: cannot open %s\n", path);
            return;
        }

        if (strlen(path) + 1 + DIRSIZ + 1 > sizeof buf) {
            printf("find: path too long\n");
            close(fd);
            return;
        }

        strcpy(buf, path);
        p = buf + strlen(buf);
        *p++ = '/';

        while (read(fd, &de, sizeof(de)) == sizeof(de)) {
            if (de.inum == 0)
                continue;

            memmove(p, de.name, DIRSIZ);
            p[DIRSIZ] = 0;

            if (strcmp(de.name, ".") == 0 || strcmp(de.name, "..") == 0)
                continue;

            find(buf, target);   // recurse
        }
        close(fd);
    }
}   

int main(int argc, char *argv[]) {
    if (argc < 3) {
        fprintf(2, "usage: find <path> <filename>\n");
        exit(1);
    }
    find(argv[1], argv[2]);
    exit(0);
}
