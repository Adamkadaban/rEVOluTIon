#include "evo_lib.h"

/* Inspired by Pac-Man CE 1.2 by Matt "MateoConLechuga" Waltz, used with the
 * upstream permission recorded in THIRD_PARTY_NOTICES.md. Maze data is only
 * collision geometry; walls, actors, fruit and lettering are drawn here. */
enum { W=28,H=30,T=8,STEP=16 };
enum { L,D,R,U,STOP };
enum { TITLE,HELP,READY,PLAY,PAUSED,DYING,OVER,WIN,NAME };
enum { NORMAL,FRIGHT,EYES };
enum { BLACK=0x0001, WALL=0x21dd, EDGE=0x549f, DOT=0xff35, GOLD=0xffa4 };
static const char geometry[2][H][15]={
 {
 "##############","#............#","#.####.#####.#","#o#  #.#   #.#",
 "#.####.#####.#","#.............","#.####.##.####","#.####.##.####",
 "#......##....#","######.##### #","     #.##### #","     #.##     ",
 "     #.## ###=","######.## #X  ","      .   #X  ","######.## ####",
 "     #.##     ","     #.## ####","######.## ####","#............#",
 "#.####.#####.#","#.####.#####.#","#o..##....... ","###.##.##.####",
 "###.##.##.####","#......##....#","#.##########.#","#.##########.#",
 "#.............","##############"
 },{
 "##############","#......##.....","#o####.##.####","#.####.##.####",
 "#.............","###.##.#####.#","###.##.#   #.#","   .##.#####.#",
 "###.##.......#","  #.##### ####","  #.##### ####","  #......     ",
 "  #.##### ###=","  #.##### #X  ","  #.##    #X  ","###.## ## ####",
 "   .   ##     ","###.########.#","  #.########.#","  #..........#",
 "  #.#####.####","###.#####.####","#............ ","#.####.#####.#",
 "#.#  #.#####.#","#.#  #.##....#","#o#  #.##.####","#.####.##.####",
 "#.............","##############"
 }};
static const s8 dx[5]={-1,0,1,0,0},dy[5]={0,1,0,-1,0};
static const u16 colors[4]={0xfa4a,0x4eff,0xfc39,0xfd05};
static const u8 frightSecs[]={6,5,4,3,2,5,2,3,5,2,2,2,3,2,2,1,2,0};
static const u16 points[]={100,300,500,700,1000,2000,3000,5000};
typedef struct { int x,y,dir,mode,house; } Actor; /* sprite top left */
typedef struct { int x,y,value,sec; } Pop;
typedef struct { u32 magic,scores[5]; char names[5][11]; u8 levels[5]; } Records;
typedef struct {
    Actor p,b[4];
    u32 dots[H],rng,phaseMs,clockMs,score;
    int mode,want,hacked,level,lives,bonus,eaten,frame,anim;
    int second,chase,changes,fright,chain,fruit,selection,rank,cursor,alpha;
    char name[11];
    Pop pop[5];
    Records records;
    int slot;
} Game;

static int square(int x){return x*x;}
static int ab(int x){return x<0?-x:x;}
static u32 random32(Game *g){
    u32 x=g->rng; x^=x<<13; x^=x>>17; x^=x<<5; return g->rng=x;
}
static char cell(const Game *g,int x,int y){
    if((unsigned)x>=W || (unsigned)y>=H) return '#';
    return geometry[g->hacked][y][x<14?x:27-x];
}
static int pass(char c){return c=='.'||c=='o'||c==' ';}
static int fruitType(int level){return level<3?level-1:level<13?(level+1)/2:7;}
static void phase(Game *g,int m){g->mode=m;g->phaseMs=0;}
static void resetActors(Game *g){
    g->p=(Actor){106,173,STOP,NORMAL,0};
    for(int i=0;i<4;i++){
        g->b[i]=(Actor){i==1?89:i==3?121:105,i?104:85,L,NORMAL,i!=0};
    }
    for(int i=0;i<5;i++)g->pop[i].sec=0;
    g->fright=g->fruit=g->chain=g->chase=g->changes=g->frame=g->anim=0;
    g->want=STOP;g->clockMs=0;g->second=1;phase(g,READY);
}
static void nextBoard(Game *g){
    g->eaten=0;
    for(int y=0;y<H;y++){
        u32 row=0;
        for(int x=0;x<W;x++){char c=cell(g,x,y);if(c=='.'||c=='o')row|=1u<<x;}
        g->dots[y]=row;
    }
    resetActors(g);
}
static void newGame(Game *g){
    g->level=1;g->score=g->bonus=0;g->lives=2;nextBoard(g);
}
static void power(Game *g){
    int t=g->level<=18?frightSecs[g->level-1]:0;
    g->fright=t>1?t+1:t;
    g->chain=0;
    for(int i=0;i<4;i++){
        Actor *b=&g->b[i];
        if(b->mode==NORMAL){b->dir^=2;if(t)b->mode=FRIGHT;}
    }
}
static void eat(Game *g,int x,int y){
    if(!(g->dots[y]&(1u<<x)))return;
    g->dots[y]&=~(1u<<x);
    int big=cell(g,x,y)=='o';
    if(big)power(g);
    ++g->eaten;
    if(g->eaten==242){phase(g,WIN);return;} /* CE exits before addscore */
    g->score+=big?50:10;
    if(g->eaten==70||g->eaten==170)g->fruit=10;
}
/* Probe the two leading corners of the CE's inner 8x8 hit box. Testing
 * the first pellet before the second corner also matches the CE routines. */
static int probe(Game *g,Actor *a,int d,int player){
    int x=a->x+3,y=a->y+3;
    if(d==L)x--;else if(d==R)x+=8;else if(d==U)y--;else y+=8;
    for(int i=0;i<2;i++){
        char c=cell(g,x/8,y/8);
        if(!pass(c))return 0;
        if(player){eat(g,x/8,y/8);if(g->mode!=PLAY)return 0;}
        if(d==L||d==R)y+=7;else x+=7;
    }
    return 1;
}
static void move(Actor *a,int d){
    a->x+=dx[d];a->y+=dy[d];a->dir=d;
    if(a->x<0)a->x=212;else if(a->x>212)a->x=0;
}
static void playerStep(Game *g){
    Actor *p=&g->p;
    if(g->want!=STOP && g->want!=p->dir && probe(g,p,g->want,1)){
        move(p,g->want);g->anim++;
    }
    int d=p->dir==STOP?D:p->dir;
    if(g->mode==PLAY && probe(g,p,d,1)){move(p,d);g->anim++;}
}
static void target(Game *g,int i,int *tx,int *ty){
    Actor *b=&g->b[i];
    int x=(g->p.x+7)/8,y=(g->p.y+7)/8;
    if(b->mode==EYES){x=13;y=12;}
    else if(g->fright){x=random32(g)%30;y=random32(g)%30;}
    else if(!g->chase || (i==3 && square(x-(b->x+7)/8)+square(y-(b->y+7)/8)<64)){
        /* Signed bytes of the packed CE scatter targets. */
        x=i==0?27:i==1?32:i==2?-1:0;y=i==0||i==2?-8:32;
    }else if(i==2){
        if(g->p.dir==STOP)x+=4;else if(g->p.dir==D)y+=4;
        else if(g->p.dir==L)x-=4;else {x+=4;y-=4;}
    }else if(i==1){if(random32(g)&1)x-=10;else y+=10;}
    *tx=x;*ty=y;
}
static int speed(const Game *g,int i){
    const Actor *b=&g->b[i];
    if(b->mode==EYES)return 0;
    int tx=(b->x+7)/8;
    if(b->mode==FRIGHT||((b->y+7)/8==14 && (tx<5||tx>22)))return 2;
    static const u8 skip[]={3,4,6,20};
    if(!i && g->eaten>=(g->level==1?222:g->level==2?212:g->level==3?202:80))
        return g->level<4?4+g->level:0;
    return g->level<=4?skip[g->level-1]:0;
}
static void ghostStep(Game *g,int i){
    Actor *b=&g->b[i];int skip=speed(g,i);
    if(skip && !(g->frame%skip))return;
    if(b->house){
        int release=i==1 ? (g->level>=2||g->eaten>=30) :
                    i==3 ? (g->level>=3||g->eaten>=(g->level==1?60:50)):1;
        if(b->house==2 || (release && b->x==105)){
            b->house=2;b->dir=U;
            --b->y;
            if(b->y==85)b->house=0;
            if(probe(g,b,U,0))move(b,U);
        }else{
            if((b->dir!=L&&b->dir!=R)||!probe(g,b,b->dir,0))b->dir=b->dir==R?L:R;
            if(probe(g,b,b->dir,0))move(b,b->dir);
        }
        return;
    }
    int x=(b->x+7)/8,y=(b->y+7)/8,tx,ty;
    if(b->mode==EYES && x==13&&y==11){
        int d=(random32(g)&1)?L:R;
        *b=(Actor){d==R?106:104,104,d,NORMAL,1};return;
    }
    target(g,i,&tx,&ty);
    /* chkdist.asm breaks ties according to the incoming direction. */
    static const u8 order[4][3]={{U,L,D},{R,D,L},{U,R,D},{R,U,L}};
    int best=65536,chosen=STOP;
    for(int j=0;j<3;j++){
        int d=order[b->dir][j];
        if(d==U && y==11 && (x==12||x==15))continue;
        if(!probe(g,b,d,0))continue;
        int cost=square(x+dx[d]-tx)+square(y+dy[d]-ty);
        if(cost<best){best=cost;chosen=d;}
    }
    if(chosen==STOP){chosen=b->dir^2;if(!probe(g,b,chosen,0))return;}
    move(b,chosen);
    if(b->mode==EYES && probe(g,b,chosen,0))move(b,chosen);
}
static void secondTick(Game *g){
    g->second=(g->second+1)%60;
    if(!g->fright && g->second%(g->chase?20:6)==0){
        if(g->changes<9){g->changes++;g->chase^=1;}else g->chase=0;
        for(int i=0;i<4;i++)if(g->b[i].mode!=EYES)g->b[i].dir^=2;
    }
    if(g->fright && !--g->fright)
        for(int i=0;i<4;i++)if(g->b[i].mode==FRIGHT)g->b[i].mode=NORMAL;
    if(g->fruit)--g->fruit;
    for(int i=0;i<5;i++)if(g->pop[i].sec)--g->pop[i].sec;
}
static void playStep(Game *g){
    if(g->score>=10000 && !g->bonus){g->bonus=1;++g->lives;}
    playerStep(g);if(g->mode!=PLAY)return;
    g->frame=(g->frame+1)&255;
    static const u8 sequence[]={0,1,3,2};
    for(int j=0;j<4;j++)ghostStep(g,sequence[j]);
    g->clockMs+=STEP;if(g->clockMs>=1000){g->clockMs-=1000;secondTick(g);}
    for(int j=0;j<4;j++){
        Actor *b=&g->b[sequence[j]];
        if(b->mode==EYES||ab(b->x-g->p.x)>=7||ab(b->y-g->p.y)>=7)continue;
        if(b->mode==NORMAL){phase(g,DYING);return;}
        b->mode=EYES;
        int k=g->chain<3?g->chain:3;
        g->pop[k]=(Pop){b->x-1,b->y+3,200<<k,2};g->score+=200<<k;++g->chain;
    }
    if(g->fruit && g->p.x/8==13 && g->p.y/8==15){
        int v=points[fruitType(g->level)];g->score+=v;g->fruit=0;g->pop[4]=(Pop){103,128,v,2};
    }
}

/* New pixel designs: shaded player disc, scalloped ghosts, and small fruit
 * badges. Color-keyed sprites are generated into one short-lived buffer. */
static void character(AppAPI *a,int x,int y,int id,int d,int mode,int anim){
    u16 pix[14*14];int w=id<0?13:14,h=id<0?13:14;
    if(d==STOP)d=L;
    for(int j=0;j<h;j++)for(int i=0;i<w;i++){
        int u=i-6,v=j-6;u16 c=0;
        if(id<0){
            int f=u*dx[d]+v*dy[d],s=ab(u*dy[d]-v*dx[d]);
            int gap=anim==1||anim==3?1:anim==2?2:0;
            if(u*u+v*v<=38 && !(gap && f>0 && s*2<=f*gap))
                c=v==5?0xed20:GOLD;
        }else{
            if(mode!=EYES && j>=1 && (j>=6 || (u*u+v*v<40)) && i>=1&&i<=12 &&
               (j<12 || (i+anim/4)%5<3)){
                c=mode==FRIGHT?0x42df:mode==3?0xffbe:colors[id];
                if(i==12||j==13)c=(c>>1)&0x7bef;
            }
            if(mode==FRIGHT||mode==3){
                if((j==5&&(i==4||i==9))||(j==9+((i/2)&1)&&i>=3&&i<=10))c=DOT;
            }else{
                for(int e=3;e<=8;e+=5){
                    if(i>=e&&i<e+3&&j>=4&&j<=7)c=C_WHITE;
                    if(i==e+1+dx[d] && j>=5+dy[d]&&j<=6+dy[d])c=0x1152;
                }
            }
        }
        pix[j*w+i]=c;
    }
    a->draw_sprite(x,y,w,h,pix,0);
}
static void fruitPic(AppAPI *a,int x,int y,int n){
    static const u16 shades[]={0xf906,0xf228,0xfd42,0xea06,0x9ea5,0x5eff,0xff65,0xb67d};
    u16 c=shades[n];
    if(n==7){
        a->draw_rect(x+6,y+1,6,5,c);a->fill_rect(x+8,y+5,2,7,c);
        a->fill_rect(x+5,y+9,4,2,c);return;
    }
    if(!n){a->fill_circle(x+4,y+9,3,c);a->fill_circle(x+10,y+8,3,c);}
    else if(n==6){a->fill_circle(x+7,y+6,4,c);a->fill_rect(x+2,y+9,11,2,c);}
    else{a->fill_circle(x+7,y+7,n==1?4:5,c);a->fill_rect(x+6,y+10,3,n==1?3:2,c);}
    a->draw_line(x+4,y+6,x+8,y+1,0x9708);a->fill_rect(x+8,y+1,3,2,0x9708);
    a->fill_rect(x+4,y+6,2,1,C_WHITE);
}
static void drawBoard(AppAPI *a,const Game *g){
    u16 edge=g->mode==WIN && (g->phaseMs/150)%2?C_ORANGE:EDGE;
    for(int y=0;y<H;y++)for(int x=0;x<W;x++){
        int px=x*8,py=y*8;char c=cell(g,x,y);
        if(c=='#'){
            a->fill_rect(px,py,8,8,WALL);
            if(y==0||cell(g,x,y-1)!='#')a->fill_rect(px,py,8,1,edge);
            if(y==H-1||cell(g,x,y+1)!='#')a->fill_rect(px,py+7,8,1,edge);
            if(!x||cell(g,x-1,y)!='#')a->fill_rect(px,py,1,8,edge);
            if(x==W-1||cell(g,x+1,y)!='#')a->fill_rect(px+7,py,1,8,edge);
        }else if(c=='=')a->fill_rect(px,py+3,8,2,0xfbb7);
        else if(g->dots[y]&(1u<<x)){
            if(c=='o'){if((g->frame/10)%2==0)a->fill_circle(px+4,py+4,3,DOT);}
            else a->fill_rect(px+3,py+3,2,2,DOT);
        }
    }
}
static void numbers(AppAPI *a,int x,int y,u32 v,int width){
    char buf[10];buf[width]=0;while(width){buf[--width]='0'+v%10;v/=10;}
    a->draw_text(x,y,buf,C_WHITE,1);
}
static void boardFrame(AppAPI *a,Game *g){
    drawBoard(a,g);
    a->draw_text(256,10,"SCORE",C_WHITE,1);numbers(a,249,30,g->score,7);
    a->draw_text(256,60,"LEVEL",C_WHITE,1);numbers(a,264,80,g->level,3);
    for(int i=0;i<g->lives;i++)character(a,250+i*20,136,-1,L,0,1);
    a->draw_rect(244,158,61,61,EDGE);
    for(int i=0;i<=fruitType(g->level);i++)
        fruitPic(a,250+18*(i%3)+(i>=6?10:0),164+18*(i/3),i);
    if(g->fruit)fruitPic(a,106,125,fruitType(g->level));
    if(g->mode!=DYING||g->phaseMs<120){
        for(int i=0;i<4;i++){
            Actor *b=&g->b[i];int m=b->mode;
            if(m==FRIGHT&&g->fright==1&&g->frame%3==0)m=3;
            character(a,b->x,b->y,i,b->dir,m,g->frame);
        }
    }
    if(g->mode!=DYING)character(a,g->p.x,g->p.y,-1,g->p.dir,NORMAL,g->anim&3);
    else if(g->phaseMs<900){
        int r=6-(int)(g->phaseMs/150);a->fill_circle(g->p.x+6,g->p.y+6,r,GOLD);
        int k=(int)(g->phaseMs/120);for(int i=0;i<4;i++)
            a->draw_pixel(g->p.x+6+dx[i]*k,g->p.y+6+dy[i]*k,GOLD);
    }
    for(int i=0;i<5;i++)if(g->pop[i].sec)
        draw_int(a,g->pop[i].x,g->pop[i].y,g->pop[i].value,C_CYAN,1);
    if(g->mode==READY||g->mode==OVER)
        a->draw_text_center(112,128,g->mode==READY?"READY!":"GAME OVER",g->mode==READY?GOLD:C_RED,1);
    if(g->mode==PAUSED){
        a->fill_rect(71,87,82,50,BLACK);a->draw_rect(71,87,82,50,EDGE);
        a->draw_text(98,92,"QUIT?",C_WHITE,1);a->draw_text(98,108,"NO",C_WHITE,1);
        a->draw_text(98,124,"YES",C_WHITE,1);fruitPic(a,79,105+16*g->selection,0);
    }
}
static void titleFrame(AppAPI *a,Game *g){
    if(g->hacked)a->draw_text(0,0,"HACKED VERSION",C_CYAN,1);
    a->draw_text_center(160,44,"PAC-MAN",GOLD,3);
    if(g->mode==HELP){
        static const char labels[4][18]={"SHADOW   BLINKY","BASHFUL   INKY","SPEEDY   PINKY","POKEY    CLYDE"};
        static const u8 list[]={0,2,1,3};
        for(int j=0;j<4;j++){
            int i=list[j];character(a,64,97+16*j,i,D,NORMAL,0);
            a->draw_text(83,100+16*j,labels[i],colors[i],1);
        }
        a->fill_rect(67,182,2,2,DOT);a->fill_circle(68,199,3,DOT);
        a->draw_text(83,180,"10 PTS",C_WHITE,1);a->draw_text(83,196,"50 PTS",C_WHITE,1);
        character(a,175,186,0,D,FRIGHT,0);
        for(int i=0;i<4;i++){draw_int(a,195,168+14*i,200<<i,C_WHITE,1);a->draw_text(230,168+14*i,"PTS",C_WHITE,1);}
        a->draw_text_center(160,228,"BONUS LIFE AT 10000 PTS",GOLD,1);return;
    }
    character(a,120,90,-1,L,NORMAL,1);
    for(int j=0;j<4;j++)character(a,143+j*19,89,j==1?2:j==2?1:j,L,NORMAL,0);
    if(g->mode==NAME){
        a->draw_text_center(160,120,"NEW HIGH SCORE!",GOLD,1);
        for(int i=0;i<10;i++){
            char s[2]={g->name[i],0};
            a->draw_text(113+i*9,148,s,C_WHITE,1);
            a->fill_rect(113+i*9,160,7,1,i==g->cursor?GOLD:WALL);
        }
        a->draw_text_center(160,184,"ARROWS EDIT   ENTER SAVE",C_WHITE,1);return;
    }
    if((g->phaseMs/1000)%2==0)a->draw_text_center(160,124,"INSERT COIN",C_WHITE,1);
    for(int i=0;i<5;i++){
        int y=164+i*14;draw_int(a,66,y,i+1,DOT,1);
        a->draw_text(84,y,g->records.names[i],C_WHITE,1);
        numbers(a,178,y,g->records.scores[i],7);numbers(a,240,y,g->records.levels[i],3);
    }
}
static void loadRecords(AppAPI *a,Game *g){
    Records *r=&g->records;
    const u32 magic=0x504d4332u;
    g->slot=2;
    if(a->save_size(2)==sizeof *r && a->save_read(2,r,sizeof *r)==sizeof *r &&
       r->magic==0x504d4332u){
        for(int i=0;i<5;i++)r->names[i][10]=0;
        return;
    }
    for(unsigned i=0;i<sizeof *r;i++)((u8*)r)[i]=0;
    r->magic=0x504d4332u;r->scores[0]=10000;
    for(int j=0;j<5;j++)r->names[0][j]="MATEO"[j];
    for(int i=1;i<5;i++)r->names[i][0]='-';
}
static void afterGame(Game *g){
    int i=0;while(i<5&&g->score<=g->records.scores[i])i++;
    if(i==5){phase(g,TITLE);return;}
    g->rank=i;g->cursor=0;g->alpha=1;
    for(int j=0;j<10;j++)g->name[j]=' ';
    g->name[10]=0;phase(g,NAME);
}
static void editName(AppAPI *a,Game *g,int k){
    if(k==K_ENTER||k==K_2ND){
        Records *r=&g->records;
        for(int i=4;i>=g->rank;i--){
            r->scores[i]=i==g->rank?g->score:r->scores[i-1];
            r->levels[i]=i==g->rank?g->level:r->levels[i-1];
            for(int j=0;j<11;j++)r->names[i][j]=i==g->rank?g->name[j]:r->names[i-1][j];
        }
        a->save_write(2,r,sizeof *r);
        phase(g,TITLE);return;
    }
    if(k==K_LEFT)g->cursor=(g->cursor+9)%10;
    else if(k==K_RIGHT)g->cursor=(g->cursor+1)%10;
    else if(k==K_ALPHA)g->alpha^=1;
    else if(k==K_DEL)g->name[g->cursor]=' ';
    else if(k==K_UP||k==K_DOWN){
        int v=g->name[g->cursor];v=(v>='A'&&v<='Z')?v-'A'+1:0;
        v=(v+(k==K_UP?1:26))%27;g->name[g->cursor]=v?'A'+v-1:' ';
    }else if(k>=10&&k<48){
        static const char letters[]=" WRMH  ?!VQLG  :ZUPKFC  YTOJEB  XSNIDA";
        static const char digits[]="+-*/'   369)   .258(   0147,";
        int j=k-10;
        char v=g->alpha?letters[j]:j<(int)sizeof digits-1?digits[j]:' ';
        if(v!=' '){g->name[g->cursor]=v;g->cursor=(g->cursor+1)%10;}
    }
}
static int key(Game *g,AppAPI *a,int k){
    int ok=k==K_2ND||k==K_ENTER;
    if(k==K_CLEAR)return 1;
    switch(g->mode){
    case TITLE:
        if(k==K_D5)g->hacked=1;
        if(ok)phase(g,HELP);
        return k==K_DEL;
    case HELP:if(ok)newGame(g);return k==K_DEL;
    case PLAY:case READY:
        if(k>=K_DOWN&&k<=K_UP)g->want=k==K_DOWN?D:k==K_LEFT?L:k==K_RIGHT?R:U;
        if(g->mode==PLAY && (k==K_DEL||k==K_2ND)){g->selection=0;phase(g,PAUSED);}
        break;
    case PAUSED:
        if(k==K_UP||k==K_DOWN)g->selection^=1;
        if(ok)phase(g,g->selection?TITLE:PLAY);
        break;
    case OVER:if(ok)afterGame(g);return k==K_DEL;
    case NAME:editName(a,g,k);break;
    }
    return 0;
}
static void tick(Game *g){
    g->phaseMs+=STEP;
    switch(g->mode){
    case PLAY:playStep(g);break;
    case READY:if(g->phaseMs>=1000)phase(g,PLAY);break;
    case DYING:if(g->phaseMs>=1056){if(g->lives){--g->lives;resetActors(g);}else phase(g,OVER);}break;
    case WIN:if(g->phaseMs>=600){if(++g->level==256)g->level=1;nextBoard(g);}break;
    }
}
EVO_ENTRY {
    Game g;
    for(unsigned j=0;j<sizeof g;j++)((u8*)&g)[j]=0;
    g.rng=api->ticks()|1u;loadRecords(api,&g);
    u32 last=api->ticks(),acc=0;
    for(;;){
        int k=api->poll_key();if(k&&key(&g,api,k))return 0;
        u32 now=api->ticks(),dt=now-last;last=now;
        acc+=dt>128?128:dt;
        while(acc>=STEP){tick(&g);acc-=STEP;}
        api->clear(BLACK);
        if(g.mode==TITLE||g.mode==HELP||g.mode==NAME)titleFrame(api,&g);else boardFrame(api,&g);
        api->present();
        u32 work=api->ticks()-now;if(work+acc<STEP)api->delay_ms(STEP-acc-work);
    }
}
