/* A small web server for one page with the settings of the menu, so that QSSR can be set from a
   phone or a PC while the game is on the TV. Off, unless settings.txt
   says SettingsPage=On. It runs inside the payload's own loop and never
   waits for the network. Only for the home network: other addresses are not answered, and
   other websites cannot change anything through it. No address is ever logged. */
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include "web.h"
#include "settings_page.h"
#ifndef MSG_NOSIGNAL
#define MSG_NOSIGNAL 0
#endif
extern void lg(const char *fmt, ...);
extern int64_t now_ms(void);

#define CLIENTS 6
#define IDLE_MS 10000
static struct client {
    int fd;
    int64_t since;
    size_t got,head_n,sent,body_n;
    const uint8_t *body;
    char in[2048],head[640],out[1024];
} who[CLIENTS];
static int listener=-1,begun,said,wanted;
static int64_t next_try;

static int quiet(int fd) {
    const int f=fcntl(fd,F_GETFL,0),on=1;
#ifdef SO_NOSIGPIPE
    setsockopt(fd,SOL_SOCKET,SO_NOSIGPIPE,&on,sizeof on);
#else
    (void)on;
#endif
    return f>=0 && fcntl(fd,F_SETFL,f|O_NONBLOCK)>=0;
}
static void web_open(int64_t now) {
    if (!begun) {
        begun=1;
        signal(SIGPIPE,SIG_IGN);
        for (int i=0;i<CLIENTS;i++) who[i].fd=-1;
    }
    if (listener>=0 || now<next_try) return;
    next_try=now+5000;
    const int s=socket(AF_INET,SOCK_STREAM,0),on=1;
    struct sockaddr_in a;
    memset(&a,0,sizeof a);
    a.sin_family=AF_INET;
    a.sin_port=htons(WEB_PORT);
    a.sin_addr.s_addr=htonl(INADDR_ANY);
    if (s>=0) setsockopt(s,SOL_SOCKET,SO_REUSEADDR,&on,sizeof on);
    if (s<0 || bind(s,(struct sockaddr *)&a,sizeof a) || listen(s,8) || !quiet(s)) {
        if (said!=1) lg("Settings page: port %d cannot be used (%d). Trying again every 5 s",WEB_PORT,errno);
        said=1;
        if (s>=0) close(s);
        return;
    }
    listener=s;
    if (said!=2) lg("Settings page: open on port %d",WEB_PORT);
    said=2;
}
static void drop(struct client *c) {
    if (c->fd>=0) close(c->fd);
    c->fd=-1;
}
/* 10/8, 172.16/12, 192.168/16, 169.254/16 and the console itself. */
static int web_home(uint32_t a) {
    return a>>24==10 || a>>20==0xac1 || a>>16==0xc0a8 || a>>16==0xa9fe || a>>24==127;
}
static void web_accept(int64_t now) {
    for (int n=0;n<CLIENTS;n++) {
        struct sockaddr_in a;
        socklen_t size=sizeof a;
        memset(&a,0,sizeof a);
        const int s=accept(listener,(struct sockaddr *)&a,&size);
        if (s<0) {
            /* After rest mode the old socket is dead: open a new one. */
            if (errno!=EAGAIN && errno!=EWOULDBLOCK && errno!=EINTR && errno!=ECONNABORTED) {
                close(listener);
                listener=-1;
            }
            return;
        }
        struct client *c=NULL;
        for (int i=0;i<CLIENTS && !c;i++) if (who[i].fd<0) c=&who[i];
        if (!c || !web_home(ntohl(a.sin_addr.s_addr)) || !quiet(s)) { close(s); continue; }
        c->fd=s;
        c->since=now;
        c->got=c->head_n=c->sent=c->body_n=0;
    }
}
static void answer(struct client *c,const char *status,const char *type,const void *body,size_t n) {
    c->head_n=(size_t)snprintf(c->head,sizeof c->head,"HTTP/1.1 %s\r\nContent-Type: %s\r\nContent-Length: %zu\r\n"
        "Cache-Control: no-store\r\nX-Content-Type-Options: nosniff\r\nX-Frame-Options: DENY\r\nReferrer-Policy: no-referrer\r\n"
        "Content-Security-Policy: default-src 'none'; script-src 'unsafe-inline'; style-src 'unsafe-inline'; connect-src 'self'; frame-ancestors 'none'\r\n"
        "Connection: close\r\n\r\n",status,type,n);
    c->body=body;
    c->body_n=n;
    c->sent=0;
}
static void words(struct client *c,const char *status,const char *text) {
    const int n=snprintf(c->out,sizeof c->out,"%s",text);
    answer(c,status,"text/plain; charset=utf-8",c->out,(size_t)n);
}
/* The value of a header, or NULL. Ends the value with a 0 in place. */
static char *header(char *in,const char *name) {
    const size_t n=strlen(name);
    for (char *p=strstr(in,"\r\n");p && p[2] && p[2]!='\r';p=strstr(p+2,"\r\n")) {
        size_t i=0;
        while (i<n && (p[2+i]|32)==(name[i]|32)) i++;
        if (i<n || p[2+n]!=':') continue;
        char *v=p+3+n;
        return v+strspn(v," \t");
    }
    return NULL;
}
/* Only an address in numbers: a name could be another website's. */
static int web_host(const char *v) {
    unsigned dots=0,digits=0;
    if (!v) return 0;
    for (;*v && *v!='\r' && *v!=':';v++) {
        if (*v=='.') dots++;
        else if (*v>='0' && *v<='9') digits++;
        else return 0;
    }
    return dots==3 && digits>=4;
}
static int web_field(const char *query,const char *name,char *out,size_t size) {
    const size_t n=strlen(name);
    while (query && *query) {
        const size_t part=strcspn(query,"&");
        if (part>n && !strncmp(query,name,n) && query[n]=='=' && part-n-1<size) {
            memcpy(out,query+n+1,part-n-1);
            out[part-n-1]=0;
            return 1;
        }
        query+=part;
        if (*query) query++;
    }
    return 0;
}
static void route(struct client *c,const struct web_app *app) {
    char *const end=strstr(c->in,"\r\n");
    const char *host=header(c->in,"Host"),*ours=header(c->in,"X-QSSR");
    const int allowed=web_host(host),change=ours && *ours=='1';
    *end=0;
    char *path=strchr(c->in,' ');
    if (!path) { words(c,"400 Bad Request","Not understood."); return; }
    *path++=0;
    path[strcspn(path," ")]=0;
    char *query=strchr(path,'?');
    if (query) *query++=0;
    if (!allowed) { words(c,"403 Forbidden","Open this page with the PS5's address in numbers."); return; }
    if (!strcmp(c->in,"GET")) {
        if (!strcmp(path,"/")) answer(c,"200 OK","text/html; charset=utf-8",settings_page,sizeof settings_page);
        else if (!strcmp(path,"/state")) {
            const size_t n=app ? app->state(c->out,sizeof c->out) : (size_t)snprintf(c->out,sizeof c->out,"{\"game\":0}");
            answer(c,"200 OK","application/json",c->out,n);
        } else words(c,"404 Not Found","No such page.");
        return;
    }
    if (strcmp(c->in,"POST") || strcmp(path,"/set")) { words(c,"405 Method Not Allowed","Not possible."); return; }
    if (!change) { words(c,"403 Forbidden","Only the settings page can change something."); return; }
    char name[24],value[24];
    if (!web_field(query,"name",name,sizeof name) || !web_field(query,"value",value,sizeof value)) { words(c,"400 Bad Request","Not understood."); return; }
    const char *wrong=app ? app->command(name,value) : "GTA VI is not running, or QSSR was skipped this time.";
    if (wrong) words(c,"409 Conflict",wrong);
    else words(c,"200 OK","ok");
}
static int waits(ssize_t n) { return n<0 && (errno==EAGAIN || errno==EWOULDBLOCK || errno==EINTR); }
static void web_serve(struct client *c,const struct web_app *app,int64_t now) {
    if (!c->head_n) {
        const ssize_t n=recv(c->fd,c->in+c->got,sizeof c->in-1-c->got,0);
        if (waits(n)) {
            if (now-c->since>IDLE_MS) drop(c);
            return;
        }
        if (n<=0) { drop(c); return; }
        c->got+=(size_t)n;
        c->in[c->got]=0;
        if (!strstr(c->in,"\r\n\r\n")) {
            if (c->got==sizeof c->in-1) words(c,"431 Request Header Fields Too Large","Too long.");
            else return;
        } else route(c,app);
        c->since=now;
    }
    /* A few pieces in one go, then the game's turn. */
    for (int i=0;i<16;i++) {
        const void *from=NULL;
        size_t n=0;
        if (c->sent<c->head_n) from=c->head+c->sent,n=c->head_n-c->sent;
        else if (c->sent-c->head_n<c->body_n) from=c->body+(c->sent-c->head_n),n=c->body_n-(c->sent-c->head_n);
        else {
            shutdown(c->fd,SHUT_WR);
            drop(c);
            return;
        }
        const ssize_t done=send(c->fd,from,n,MSG_NOSIGNAL);
        if (waits(done)) {
            if (now-c->since>IDLE_MS) drop(c);
            return;
        }
        if (done<=0) { drop(c); return; }
        c->sent+=(size_t)done;
        c->since=now;
    }
}
void web_enable(int on) {
    if (wanted==on) return;
    wanted=on;
    next_try=0;
    if (on) return;
    for (int i=0;begun && i<CLIENTS;i++) drop(&who[i]);
    if (listener>=0) close(listener);
    listener=-1;
    said=0;
    lg("Settings page: off");
}
void web_tick(const struct web_app *app) {
    if (!wanted) return;
    const int64_t now=now_ms();
    web_open(now);
    if (listener<0) return;
    web_accept(now);
    for (int i=0;i<CLIENTS;i++) if (who[i].fd>=0) web_serve(&who[i],app,now);
}
int web_busy(void) {
    for (int i=0;begun && i<CLIENTS;i++) if (who[i].fd>=0) return 1;
    return 0;
}
