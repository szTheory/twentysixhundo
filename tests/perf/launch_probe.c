#define _POSIX_C_SOURCE 200809L
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

/* Invoke the exact ordinary product binary. No test CLI, loader injection,
 * timeout-as-success or desktop activation. Startup is positively observed,
 * then a normal terminal signal must traverse common teardown and exit0. */
static int launch(const char *executable,const char *rom,int signal_number)
{
    int descriptors[2],status=0;char output[16384];size_t used=0;
    if(pipe(descriptors))return 2;
    pid_t child=fork();
    if(child<0) {close(descriptors[0]);close(descriptors[1]);return 2;}
    if(!child) {
        close(descriptors[0]);
        if(dup2(descriptors[1],STDOUT_FILENO)<0 || dup2(descriptors[1],STDERR_FILENO)<0)_exit(125);
        close(descriptors[1]);
        execl(executable,executable,"--rom",rom,"--board","unbanked-2k",(char *)NULL);
        _exit(126);
    }
    close(descriptors[1]);
    if(fcntl(descriptors[0],F_SETFL,O_NONBLOCK)<0)goto failed;
    int ready=0,signaled=0,exited=0;
    for(unsigned turn=0;turn<200&&!exited;++turn) {
        struct pollfd p={descriptors[0],POLLIN,0};
        int polled=poll(&p,1,25);
        if(polled<0&&errno!=EINTR)goto failed;
        ssize_t n;
        while(used<sizeof output-1 && (n=read(descriptors[0],output+used,sizeof output-1-used))>0)used+=(size_t)n;
        output[used]=0;
        if(strstr(output,"SDL3_DUMMY_READY: dummy video/audio hidden software renderer"))ready=1;
        if(ready&&!signaled) {
            /* Let startup settle before signaling: some platforms arm their
             * terminal handlers a few milliseconds after the ready line, and a
             * real launcher never signals during that window. */
            const struct timespec settle={0,50000000};
            nanosleep(&settle,NULL);
            if(kill(child,signal_number))goto failed;
            signaled=1;
        }
        pid_t result=waitpid(child,&status,WNOHANG);
        if(result<0)goto failed;
        exited=result==child;
        if(!exited && (p.revents&POLLHUP)) {
            const struct timespec pause={0,25000000};nanosleep(&pause,NULL);
        }
    }
    close(descriptors[0]);
    if(!exited) {kill(child,SIGKILL);waitpid(child,&status,0);return 1;}
    if(!ready || !signaled || !WIFEXITED(status) || WEXITSTATUS(status)) {
        fprintf(stderr,"PRODUCT_LAUNCH_FAILURE: ready=%d signal=%d status=%d\n%s",ready,signaled,status,output);return 1;
    }
    printf("PRODUCT_LAUNCH_PASS: exact product dummy hidden/software signal=%d exit=0\n",signal_number);return 0;
failed:
    kill(child,SIGKILL);waitpid(child,&status,0);close(descriptors[0]);return 2;
}
int main(int argc,char **argv)
{
    if(argc!=3 || setenv("SDL_VIDEO_DRIVER","dummy",1) || setenv("SDL_AUDIO_DRIVER","dummy",1))return 2;
    return launch(argv[1],argv[2],SIGINT) || launch(argv[1],argv[2],SIGTERM);
}
