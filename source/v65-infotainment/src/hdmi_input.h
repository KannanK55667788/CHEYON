/* Private loopback TCP input channel, forwarded through SSH. Main UI thread only.
 * 5-byte records: event type (1 down,2 move,3 up,4 cancel), x,y big-endian.
 */
struct hi_input {int listenfd,fd,down; unsigned char rec[5]; size_t used;};
static void hi_cancel(struct hi_input *i){i->down=0;map_drag=0;map_delay=.10;}
static void hi_disconnect(struct hi_input *i){if(i->fd>=0)close(i->fd);i->fd=-1;i->used=0;hi_cancel(i);}
static int hi_start(struct hi_input *i,int port){
    i->listenfd=socket(AF_INET,SOCK_STREAM,0); if(i->listenfd<0)return 0;
    int one=1;setsockopt(i->listenfd,SOL_SOCKET,SO_REUSEADDR,&one,sizeof one);
    struct sockaddr_in a={.sin_family=AF_INET,.sin_port=htons(port),.sin_addr.s_addr=htonl(INADDR_LOOPBACK)};
    if(bind(i->listenfd,(struct sockaddr*)&a,sizeof a)||listen(i->listenfd,1)||fcntl(i->listenfd,F_SETFL,O_NONBLOCK)<0){close(i->listenfd);i->listenfd=-1;return 0;}
    fprintf(stderr,"INPUT_LISTEN=127.0.0.1:%d\n",port);return 1;
}
static void hi_event(struct hi_input *i){
    int type=i->rec[0];
    /* Existing Stage 4 host protocol always uses 800x480 logical units. */
    int rx=(i->rec[1]<<8)|i->rec[2],ry=(i->rec[3]<<8)|i->rec[4];
    float x=rx*W/800.f,y=ry*H/480.f;
    if(type==4){hi_cancel(i);return;}
    if(type==3){hi_cancel(i);return;}
    if(x<0||x>=W||y<0||y>=H)return;
    if(type==1&&!i->down){i->down=1;
        if(cp_pending()&&video_parked()&&!cc_reverse){click(x,y);return;}
        if(ui.page==NAV&&!design_map_control(x,y)&&hit(x,y,MAP_X,MAP_Y,MAP_W,MAP_H)){phone_follow=0;map_drag=1;map_last_x=x;map_last_y=y;}
        else click(x,y);
    }else if(type==2&&i->down){if(map_drag&&ui.page==NAV)map_pan(x,y);}
}
static void hi_poll(struct hi_input *i){
    if(i->listenfd<0)return;
    if(i->fd<0){i->fd=accept(i->listenfd,NULL,NULL);if(i->fd<0)return;
        if(fcntl(i->fd,F_SETFL,O_NONBLOCK)<0){hi_disconnect(i);return;}
        fprintf(stderr,"INPUT_CONNECTED\n");}
    for(int k=0;k<32;k++){
        ssize_t n=recv(i->fd,i->rec+i->used,5-i->used,0);
        if(n==0){hi_disconnect(i);break;}
        if(n<0){if(errno!=EAGAIN&&errno!=EWOULDBLOCK&&errno!=EINTR)hi_disconnect(i);break;}
        i->used+=(size_t)n;if(i->used==5){hi_event(i);i->used=0;}
    }
}
static void hi_stop(struct hi_input *i){hi_disconnect(i);if(i->listenfd>=0)close(i->listenfd);i->listenfd=-1;}
