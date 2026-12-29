/* Test fixture. All traffic stays inside this guest. */
#define _GNU_SOURCE
#include <arpa/inet.h>
#include <assert.h>
#include <fcntl.h>
#include <netinet/tcp.h>
#include <sched.h>
#include <stdio.h>
#include <sys/time.h>
#include <unistd.h>

static struct sockaddr_in addr(const char *ip, int port)
{
    struct sockaddr_in a = { .sin_family=AF_INET, .sin_port=htons(port) };
    assert(inet_pton(AF_INET, ip, &a.sin_addr)==1);
    return a;
}

static int sock_in(const char *ns, int family, int type)
{
    int fd=open(ns,O_RDONLY);
    assert(fd>=0 && setns(fd,CLONE_NEWNET)==0);
    close(fd);
    int s=socket(family,type,0);
    struct timeval wait={.tv_sec=4};
    assert(s>=0 && setsockopt(s,SOL_SOCKET,SO_RCVTIMEO,&wait,sizeof(wait))==0);
    return s;
}

static int endpoint(const char *ns, const char *ip, int port, int type)
{
    int s=sock_in(ns,AF_INET,type);
    struct sockaddr_in a=addr(ip,port);
    assert(bind(s,(void *)&a,sizeof(a))==0);
    return s;
}

static void barrier(const char *path)
{
    int fd=open(path,O_CREAT|O_WRONLY,0600);
    assert(fd>=0);
    close(fd);
    for (int i=0;i<1000;i++) {
        if (access(path,F_OK)!=0) return;
        usleep(20000);
    }
    assert(0);
}

static void datagrams(int lan,int wan,int count,int up,int down)
{
    char buf[1200]={0};
    for (int i=0;i<count;i++) {
        struct sockaddr_in peer;
        socklen_t n=sizeof(peer);
        assert(send(lan,buf,up,0)==up);
        assert(recvfrom(wan,buf,sizeof(buf),0,(void *)&peer,&n)==up);
        assert(ntohl(peer.sin_addr.s_addr)==0xc6336401); /* NAT on the router */
        assert(sendto(wan,buf,down,0,(void *)&peer,n)==down);
        assert(recv(lan,buf,sizeof(buf),0)==down);
    }
}

static void blocks(int from,int to,int n)
{
    char buf[1200]={0};
    for(int i=0;i<n;i++) {
        assert(send(from,buf,sizeof(buf),0)==sizeof(buf));
        assert(recv(to,buf,sizeof(buf),MSG_WAITALL)==sizeof(buf));
        usleep(1000);
    }
}

int main(void)
{
    struct sockaddr_in6 a6={.sin6_family=AF_INET6,.sin6_port=htons(32006)};
    int listen6=sock_in("/var/run/netns/wan",AF_INET6,SOCK_STREAM);
    assert(listen(listen6,1)==0);
    struct sockaddr_in6 dest6;
    socklen_t len6=sizeof(dest6);
    assert(getsockname(listen6,(void *)&dest6,&len6)==0);
    assert(inet_pton(AF_INET6,"2001:db8:2::2",&dest6.sin6_addr)==1);
    int client6=sock_in("/var/run/netns/lan",AF_INET6,SOCK_STREAM);
    assert(bind(client6,(void *)&a6,sizeof(a6))==0);
    assert(connect(client6,(void *)&dest6,sizeof(dest6))==0);
    int peer6=accept(listen6,NULL,NULL);
    assert(peer6>=0);
    struct sockaddr_in dst=addr("198.51.100.2",31001);
    int server=endpoint("/var/run/netns/wan","198.51.100.2",31001,SOCK_DGRAM);
    int listener=endpoint("/var/run/netns/wan","198.51.100.2",31001,SOCK_STREAM);
    assert(listen(listener,4)==0);
    int client[4];
    for (int i=0;i<4;i++) {
        client[i]=endpoint("/var/run/netns/lan","192.0.2.2",32001+i,SOCK_DGRAM);
        assert(connect(client[i],(void *)&dst,sizeof(dst))==0);
        datagrams(client[i],server,4,32,32);
    }
    int tcp=endpoint("/var/run/netns/lan","192.0.2.2",32005,SOCK_STREAM);
    assert(connect(tcp,(void *)&dst,sizeof(dst))==0);
    int peer=accept(listener,NULL,NULL);
    int one=1;
    assert(peer>=0 && setsockopt(peer,IPPROTO_TCP,TCP_NODELAY,&one,sizeof(one))==0);
    datagrams(client[0],server,60,1200,32);
    datagrams(client[3],server,60,32,1200);
    blocks(peer,tcp,60);
    blocks(peer6,client6,60);
    barrier("/tmp/below");
    datagrams(client[0],server,100,1200,32);
    datagrams(client[1],server,1150,96,96);
    datagrams(client[2],server,160,1200,32);
    datagrams(client[3],server,100,32,1200);
    blocks(peer,tcp,100);
    blocks(peer6,client6,100);
    usleep(100000);
    barrier("/tmp/above");
    /* Only the established download remains active. */
    blocks(peer,tcp,200);
    usleep(200000);
    barrier("/tmp/after");
    datagrams(client[1],server,10,96,96);
    barrier("/tmp/fallback");
    return 0;
}
