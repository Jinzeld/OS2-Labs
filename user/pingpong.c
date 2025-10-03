#include "kernel/types.h"
#include "user/user.h"


int main(void){
    int p1[2], p2[2];          // two pipes
    char buf[1];               // buffer to read data from pipe

    pipe(p1);               // parent -> child
    pipe(p2);               // child -> parent

    if(fork() == 0){
        //child
        read(p1[0], buf, 1);      // read data from parent
        printf("%d: received ping\n", getpid());
        write(p2[1], "b", 1);     // send data to parent
        exit(0);
    } else {
        // parent
        write(p1[1], "x", 1);     // send data to child
        read(p2[0], buf, 1);      // read data from child
        printf("%d: received pong\n", getpid());
        wait(0);                  // wait for child to exit
        exit(0);
    }
}