#define _POSIX_C_SOURCE 200809L
#include "protocol.h"
#include <arpa/inet.h>
#include <errno.h>
#include <netdb.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>

static void usage(const char *p) {
    fprintf(stderr, "Usage: %s --server IP [--port 5005] [--count 30] [--interval-ms 500] [--timeout-ms 1000] [--client-id ID] [--output FILE] [--simulated-offset-ms N]\n", p);
}
int main(int argc, char **argv) {
    const char *server_ip = "127.0.0.1", *client_id = "client", *output = "results/client.csv";
    int port = DEFAULT_PORT, count = 30, interval_ms = 500, timeout_ms = 1000;
    double simulated_offset_ms = 0.0;
    for (int i=1; i<argc; i++) {
        if (!strcmp(argv[i], "--server") && i+1<argc) server_ip=argv[++i];
        else if (!strcmp(argv[i], "--port") && i+1<argc) port=atoi(argv[++i]);
        else if (!strcmp(argv[i], "--count") && i+1<argc) count=atoi(argv[++i]);
        else if (!strcmp(argv[i], "--interval-ms") && i+1<argc) interval_ms=atoi(argv[++i]);
        else if (!strcmp(argv[i], "--timeout-ms") && i+1<argc) timeout_ms=atoi(argv[++i]);
        else if (!strcmp(argv[i], "--client-id") && i+1<argc) client_id=argv[++i];
        else if (!strcmp(argv[i], "--output") && i+1<argc) output=argv[++i];
        else if (!strcmp(argv[i], "--simulated-offset-ms") && i+1<argc) simulated_offset_ms=atof(argv[++i]);
        else { usage(argv[0]); return 2; }
    }
    if (count < 1 || interval_ms < 0 || timeout_ms < 1) { usage(argv[0]); return 2; }
    int sock=socket(AF_INET, SOCK_DGRAM, 0);
    if (sock<0) { perror("socket"); return 1; }
    struct timeval tv={.tv_sec=timeout_ms/1000, .tv_usec=(timeout_ms%1000)*1000};
    if (setsockopt(sock,SOL_SOCKET,SO_RCVTIMEO,&tv,sizeof(tv))<0) perror("setsockopt");
    struct sockaddr_in server;
    memset(&server,0,sizeof(server)); server.sin_family=AF_INET; server.sin_port=htons((uint16_t)port);
    if (inet_pton(AF_INET,server_ip,&server.sin_addr)!=1) { fprintf(stderr,"Use an IPv4 address for --server\n"); close(sock); return 2; }
    FILE *csv=fopen(output,"w");
    if (!csv) { perror("fopen output (create its directory first)"); close(sock); return 1; }
    fprintf(csv,"client_id,seq,t1_client_send,t2_server_receive,t3_server_send,t4_client_receive,round_trip_delay_ms,clock_offset_ms,estimated_error_ms,known_offset_ms,absolute_estimation_error_ms,timeout\n");
    printf("Client %s -> %s:%d; writing %s\n",client_id,server_ip,port,output);
    for (int seq=1; seq<=count; seq++) {
        double t1=wall_time_sec()+simulated_offset_ms/1000.0;
        char req[MAX_PACKET]; int req_n=snprintf(req,sizeof(req),"SYNC_REQ,%d,%.9f\n",seq,t1);
        int timed_out=0; double t2=0,t3=0,t4=0,delay_ms=0,offset_ms=0,err_ms=0,abs_err=0;
        char response[MAX_PACKET]={0};
        if (sendto(sock,req,(size_t)req_n,0,(struct sockaddr *)&server,sizeof(server))<0) { perror("sendto"); timed_out=1; }
        else {
            ssize_t n=recvfrom(sock,response,sizeof(response)-1,0,NULL,NULL);
            if (n<0) { if (errno==EAGAIN || errno==EWOULDBLOCK) timed_out=1; else { perror("recvfrom"); timed_out=1; } }
            else {
                response[n]='\0'; char type[32]={0}; unsigned long long rseq=0; double echoed_t1=0;
                if (sscanf(response,"%31[^,],%llu,%lf,%lf,%lf",type,&rseq,&echoed_t1,&t2,&t3)!=5 || strcmp(type,"SYNC_REPLY") || rseq!=(unsigned long long)seq) timed_out=1;
                else {
                    t4=wall_time_sec()+simulated_offset_ms/1000.0;
                    delay_ms=((t4-t1)-(t3-t2))*1000.0;
                    offset_ms=(((t2-t1)+(t3-t4))/2.0)*1000.0;
                    err_ms=offset_ms<0?-offset_ms:offset_ms;
                    // The simulated offset is known ground truth; expected server-minus-client is its negative.
                    double true_server_minus_client=-simulated_offset_ms;
                    abs_err=offset_ms-true_server_minus_client; if(abs_err<0) abs_err=-abs_err;
                    printf("%s seq=%d RTT=%.3f ms offset=%.3f ms estimated_error=%.3f ms\n",client_id,seq,delay_ms,offset_ms,err_ms);
                }
            }
        }
        if (timed_out) printf("%s seq=%d TIMEOUT/invalid reply\n",client_id,seq);
        fprintf(csv,"%s,%d,%.9f,%.9f,%.9f,%.9f,",client_id,seq,t1,t2,t3,t4);
        if(timed_out) fprintf(csv,",,,%.3f,,1\n",simulated_offset_ms);
        else fprintf(csv,"%.3f,%.3f,%.3f,%.3f,%.3f,0\n",delay_ms,offset_ms,err_ms,simulated_offset_ms,abs_err);
        fflush(csv);
        if(seq<count) sleep_ms(interval_ms);
    }
    fclose(csv); close(sock);
    printf("Results saved to %s\n",output);
    return 0;
}
