#include "kernel/types.h"
#include "user/user.h"


int main(int argc, char *argv[]){

    
    if(argc < 2){
        fprintf(2, "Usage: sleep <ticks>\n");
        exit(1);
    }

    int ticks = atoi(argv[1]);     // covert strig arguments into string
    sleep(ticks);                   //call sleep system
    exit(0);

}
