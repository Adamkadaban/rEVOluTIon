#include "evo_api.h"
#include "evo_lib.h"
#include "../save.h"

/* ChessCE-inspired frontend. Independent engine and piece artwork.
 * See THIRD_PARTY_NOTICES.md. a8 = 0, h1 = 63; side is +1 white, -1 black. */
enum { P=1, N, B, R, Q, K };
enum { PLAY, CHECK, MATE, STALE };
enum { HOME, SETUP, BOARD, FINISH };
enum { HUMAN_CPU, CPU_CPU, HUMAN_HUMAN };
#define INF 30000
#define GREY 0x7bef
#define ALERT 0xb800
typedef struct { u8 mode, black, black_first; } Options;
typedef struct {
    s8 cell[64], side, ep;
    u8 rights;  /* a8 h8 a1 h1 */
} Position;
typedef struct {
    Position pos;
    Options opt;
    u8 cursor[2], moved[2];
    s8 selected[2];
    u32 steps, rng;
} Game;
typedef struct { u8 from,to; } Move;
typedef struct { s8 captured, piece, ep; u8 rights; } Undo;
static int mag(int x) { return x<0?-x:x; }
static int white(const Position *p) { return p->side>0; }
static int cpu(const Game *g) {
    return g->opt.mode==CPU_CPU ||
        (g->opt.mode==HUMAN_CPU && white(&g->pos)==g->opt.black);
}
static void reset(Game *g, Options opt, u32 seed) {
    static const s8 rank[8]={R,N,B,Q,K,B,N,R};
    for (int i=0;i<64;i++)
        g->pos.cell[i]=i<8?-rank[i]:i<16?-P:i<48?0:i<56?P:rank[i-56];
    g->opt=opt; g->pos.side=opt.black_first?-1:1;
    g->pos.ep=-1; g->pos.rights=15; g->steps=0; g->rng=seed;
    for(int i=0;i<2;i++) { g->cursor[i]=56; g->selected[i]=-1; g->moved[i]=0; }
}

/* Scan rays from the attacked square. Knights use the other eight offsets. */
static const s8 dx[16]={1,-1,0,0,1,-1,1,-1,2,2,-2,-2,1,-1,1,-1};
static const s8 dy[16]={0,0,1,-1,1,1,-1,-1,1,-1,1,-1,2,2,-2,-2};
static int next_square(int sq,int d) {
    int x=sq%8+dx[d], y=sq/8+dy[d];
    return ((unsigned)x<8 && (unsigned)y<8)?8*y+x:-1;
}
static int attacked(const Position *p,int sq,int by) {
    for(int d=0;d<16;d++) {
        int t=sq,dist=0;
        while((t=next_square(t,d))>=0) {
            dist++;
            int man=p->cell[t]*by;
            if(man) {
                if(d<8 && (man==Q || man==(d<4?R:B) || (dist==1 &&
                    (man==K || (man==P && d>=4 && dy[d]==by))))) return 1;
                if(d>=8 && man==N) return 1;
                break;
            }
            if(d>=8) break;
        }
    }
    return 0;
}
static int check(const Position *p,int side) {
    for(int i=0;i<64;i++) if(p->cell[i]==side*K) return attacked(p,i,-side);
    return 1;
}
static int rook_bit(int sq) {
    return sq==0?1:sq==7?2:sq==56?4:sq==63?8:0;
}
static void make(Position *p,Move m,Undo *u) {
    int f=m.from,t=m.to,delta=t-f,side=p->side,man=p->cell[f]*side;
    u->piece=p->cell[f]; u->captured=p->cell[t]; u->rights=p->rights; u->ep=p->ep;
    p->cell[t]=p->cell[f]; p->cell[f]=0;
    if(man==P && t==p->ep) p->cell[t+8*side]=0;
    p->ep=(man==P && mag(delta)==16)?(f+t)/2:-1;
    if(man==P && (t<8 || t>=56)) p->cell[t]=side*Q;
    p->rights &= ~(rook_bit(f)|rook_bit(t));
    if(man==K) {
        p->rights &= side==1?3:12;
        if(mag(delta)==2) {
            p->cell[f+(delta>0?3:-4)]=0; p->cell[(f+t)/2]=side*R;
        }
    }
    p->side=-side;
}
static void unmake(Position *p,Move m,Undo u) {
    int f=m.from,t=m.to,side=-p->side;
    p->side=side; p->ep=u.ep; p->rights=u.rights;
    p->cell[f]=u.piece; p->cell[t]=u.captured;
    if(u.piece==side*P && t==u.ep) p->cell[t+8*side]=-side*P;
    if(u.piece==side*K && mag(t-f)==2) {
        p->cell[(f+t)/2]=0; p->cell[f+(t>f?3:-4)]=side*R;
    }
}
static int can_castle(const Position *p,int f,int dir) {
    int r=f+(dir>0?3:-4);
    if(f!=(white(p)?60:4) || !(p->rights&rook_bit(r)) || p->cell[r]!=p->side*R) return 0;
    for(int t=f+dir;t!=r;t+=dir) if(p->cell[t]) return 0;
    return !attacked(p,f,-p->side) && !attacked(p,f+dir,-p->side);
}

/* Resumable pseudo-legal move generator: no recursive move arrays.
 * Pawn candidates: advance, double, left capture, right capture.
 * King directions 8/9 are queen-/king-side castles. */
typedef struct { int f,dir,ray; } Iter;
static int generate(const Position *p, Iter *it, Move *m) {
    while(it->f<64) {
        int f=it->f,man=p->cell[f]*p->side;
        int limit=man==P?4:man==K?10:man==R?4:8;
        if(man<=0 || it->dir==limit) { it->f++; it->dir=0; it->ray=-1; continue; }
        int d=it->dir, t=-1;
        if(man==P) {
            it->dir++;
            t=f-8*p->side;
            if((unsigned)t>=64) continue;
            if(d<2) {
                if(p->cell[t]) continue;
                if(d==1) {
                    if(f/8!=(white(p)?6:1)) continue;
                    t-=8*p->side; if(p->cell[t]) continue;
                }
            } else {
                int off=d==2?-1:1;
                if((unsigned)(f%8+off)>=8) continue;
                t+=off;
                if(!p->cell[t] && !(t==p->ep && p->cell[t+8*p->side]==-p->side*P)) continue;
            }
        } else if(man==K && d>=8) {
            int dir=d==8?-1:1; it->dir++;
            if(!can_castle(p,f,dir)) continue;
            t=f+2*dir;
        } else {
            if(man==B && d<4) { it->dir=4; continue; }
            t=next_square(it->ray<0?f:it->ray,d+(man==N?8:0));
            if(t<0 || p->cell[t] || man==K || man==N) { it->ray=-1; it->dir++; }
            else it->ray=t;
            if(t<0) continue;
        }
        if(p->cell[t]*p->side>0 || p->cell[t]==-p->side*K) continue;
        m->from=f; m->to=t; return 1;
    }
    return 0;
}
static int try_move(Position *p,Move m,Undo *u) {
    make(p,m,u);
    if(!check(p,-p->side)) return 1;
    unmake(p,m,*u); return 0;
}
static int play(Game *g,int from,int to) {
    Iter it={from,0,-1}; Move m; Undo u;
    while(generate(&g->pos,&it,&m) && m.from==from) {
        if(m.to!=to || !try_move(&g->pos,m,&u)) continue;
        int prev=!white(&g->pos);
        g->selected[prev]=-1; g->moved[prev]=1; g->steps++; return 1;
    }
    return 0;
}
static int status(Position *p) {
    Iter it={0,0,-1}; Move m; Undo u;
    int threatened=check(p,p->side);
    while(generate(p,&it,&m)) if(try_move(p,m,&u)) {
        unmake(p,m,u); return threatened?CHECK:PLAY;
    }
    return threatened?MATE:STALE;
}

/* Iterative-deepening negamax with capture-first alpha-beta pruning and
 * bounded capture extensions. Keep the last fully searched root move. */
static int evaluate(const Position *p) {
    static const s16 worth[]={0,100,315,330,500,900,0};
    int total=0;
    for(int i=0;i<64;i++) {
        int piece=p->cell[i]; if(!piece) continue;
        int man=mag(piece),s=piece>0?1:-1,r=i/8,f=i%8;
        int center=14-mag(2*f-7)-mag(2*r-7),advance=s>0?6-r:r-1;
        int val=worth[man];
        if(man==P) val+=4*advance+center+advance*advance;
        if(man==N || man==B) val+=3*center+(advance>=0?8:0);
        if(man==K) val+=-2*center+((f<=2||f>=6)&&advance<0?30:0);
        total+=s*val;
    }
    return total*p->side;
}
typedef struct { AppAPI *api; int nodes,stop,key; Move best,prior; } Search;
static int search(Search *s,Position *p,int depth,int ply,int alpha,int beta) {
    if(++s->nodes>6000) { s->stop=1; return 0; }
    if(!(s->nodes&127)) {
        int k=s->api->poll_key();
        if(k==K_DEL || k==K_CLEAR) { s->stop=1; s->key=k; return 0; }
    }
    int incheck=check(p,p->side),best=-INF,found=0;
    if(depth<=0) {
        int stand=evaluate(p);
        if(depth<=-2) return stand;
        if(!incheck) {
            if(stand>=beta) return stand;
            if(stand>alpha) alpha=stand;
            best=stand;
        }
    }
    /* At the root search the previous iteration's principal move first. */
    for(int pass=(!ply?0:1);pass<3;pass++) {
        Iter it={0,0,-1}; Move m; Undo u;
        while(generate(p,&it,&m)) {
            int principal=!ply && m.from==s->prior.from && m.to==s->prior.to;
            int tactical=p->cell[m.to] || (mag(p->cell[m.from])==P &&
                (m.to==p->ep || m.to<8 || m.to>=56));
            if(pass!=(principal?0:tactical?1:2)) continue;
            if(!incheck && depth<=0 && !tactical) continue;
            if(!try_move(p,m,&u)) continue;
            found=1;
            int score=-search(s,p,depth-1,ply+1,-beta,-alpha);
            unmake(p,m,u);
            if(s->stop) return 0;
            if(score>best) { best=score; if(!ply) s->best=m; }
            if(score>alpha) alpha=score;
            if(alpha>=beta) return best;
        }
    }
    return !found && (incheck || depth>0)?(incheck?-INF+ply:0):best;
}
static int computer(AppAPI *api,Game *g) {
    int w=white(&g->pos);
    if(!g->moved[w]) {
        /* The six CE opening choices; mirror ranks for black. */
        static const u8 openings[6][2]={{62,45},{50,34},{51,35},{52,36},{54,46},{57,42}};
        g->rng=g->rng*1664525u+1013904223u;
        int flip=w?0:56,start=(g->rng>>16)%6;
        for(int j=0;j<6;j++) {
            int i=(start+j)%6;
            if(play(g,openings[i][0]^flip,openings[i][1]^flip)) return 0;
        }
    }
    Search s;
    s.api=api; s.nodes=s.stop=s.key=0;
    s.prior.from=s.prior.to=255; s.best=s.prior;
    for(int depth=1;depth<=4;depth++) {
        int score=search(&s,&g->pos,depth,0,-INF,INF);
        if(s.stop) break;
        s.prior=s.best;
        if(score>INF-32 || score<-INF+32) break;
    }
    if(!s.key && s.prior.from!=255) play(g,s.prior.from,s.prior.to);
    return s.key;
}

#define CHESS_SAVE "CHESSSV", 1, 0x01434543   /* file, old slot, "CEC\1" */
/* Versioned, padding-independent save. One file; invalid records don't
 * overwrite setup or in-progress state. Hash covers every payload byte. */
enum { SAVE_BYTES=90 };
static u16 digest(const u8 *buf) {
    u16 h=0x9ab3;
    for(int i=0;i<SAVE_BYTES-2;i++) h=(u16)((h<<5)|(h>>11))^buf[i];
    return h;
}
static void save(AppAPI *api,const Game *g) {
    u8 b[SAVE_BYTES];
    b[0]='C'; b[1]='E'; b[2]='C'; b[3]=1;
    for(int i=0;i<64;i++) b[4+i]=g->pos.cell[i]+K;
    b[68]=white(&g->pos); b[69]=g->pos.ep+1; b[70]=g->pos.rights;
    b[71]=g->opt.mode; b[72]=g->opt.black; b[73]=g->opt.black_first;
    for(int i=0;i<2;i++) {
        b[74+i]=g->cursor[i]; b[76+i]=g->selected[i]+1; b[78+i]=g->moved[i];
    }
    for(int i=0;i<4;i++) { b[80+i]=g->steps>>(8*i); b[84+i]=g->rng>>(8*i); }
    u16 tag=digest(b); b[88]=tag; b[89]=tag>>8;
    store_save(api,CHESS_SAVE,b,sizeof b);
}
static int load(AppAPI *api,Game *g) {
    u8 b[SAVE_BYTES];
    if(!load_save(api,CHESS_SAVE,b,sizeof b) ||
       b[0]!='C'||b[1]!='E'||b[2]!='C'||b[3]!=1||digest(b)!=(b[88]+256*b[89])) return 0;
    if(b[68]>1 || b[69]>64 || b[70]>15 || b[71]>2 || b[72]>1 || b[73]>1 ||
       b[74]>63 || b[75]>63 || b[76]>64 || b[77]>64 || b[78]>1 || b[79]>1) return 0;
    int kings[2]={0,0};
    for(int i=0;i<64;i++) {
        if(b[i+4]>2*K) return 0;
        if(b[i+4]==0 || b[i+4]==2*K) kings[b[i+4]!=0]++;
    }
    if(kings[0]!=1 || kings[1]!=1) return 0;
    if(b[69] && (b[69]-1)/8!=(b[68]?2:5)) return 0;
    for(int i=0;i<64;i++) g->pos.cell[i]=(int)b[4+i]-K;
    g->pos.side=b[68]?1:-1; g->pos.ep=(int)b[69]-1; g->pos.rights=b[70];
    g->opt=(Options){b[71],b[72],b[73]};
    for(int i=0;i<2;i++) {
        g->cursor[i]=b[74+i]; g->selected[i]=(int)b[76+i]-1; g->moved[i]=b[78+i];
    }
    g->steps=g->rng=0;
    for(int i=0;i<4;i++) { g->steps|=(u32)b[80+i]<<(8*i); g->rng|=(u32)b[84+i]<<(8*i); }
    return 1;
}

/* Original 16x19 silhouettes. One mask per piece; the outline and bevel
 * are generated in RGB565. The empty pixels leave the board untouched. */
static const u16 shapes[6][19]={
    {0,0,0,0x0180,0x03c0,0x07e0,0x07e0,0x03c0,0x0180,0x07e0,
     0x07e0,0x03c0,0x03c0,0x03c0,0x07e0,0x0ff0,0x1ff8,0x1ff8,0},
    {0,0x0440,0x06c0,0x0fe0,0x1ff0,0x3ff0,0x7bb8,0x7ff8,0x7e78,0x3cf8,
     0x01f8,0x03f0,0x07f0,0x0fe0,0x0ff0,0x1ff8,0x3ffc,0x3ffc,0},
    {0x0180,0x03c0,0x0180,0x03c0,0x07a0,0x0f30,0x0e70,0x1cf8,0x1ff8,0x0ff0,
     0x07e0,0x0ff0,0x07e0,0x03c0,0x07e0,0x0ff0,0x3ffc,0x3ffc,0},
    {0,0x366c,0x366c,0x3ffc,0x3ffc,0x1ff8,0x0ff0,0x0ff0,0x07e0,0x07e0,
     0x07e0,0x07e0,0x07e0,0x0ff0,0x0ff0,0x1ff8,0x3ffc,0x3ffc,0},
    {0,0x0180,0x2184,0x33cc,0x5bda,0x5bda,0x3ffc,0x1ff8,0x1ff8,0x0ff0,
     0x1ff8,0x0ff0,0x07e0,0x07e0,0x0ff0,0x1ff8,0x3ffc,0x3ffc,0},
    {0x0180,0x07e0,0x07e0,0x0180,0x0db0,0x1ff8,0x3ffc,0x3ffc,0x1ff8,0x0ff0,
     0x1ff8,0x0ff0,0x07e0,0x07e0,0x0ff0,0x1ff8,0x3ffc,0x3ffc,0}
};
static void piece(AppAPI *a,int x,int y,int man) {
    const u16 *mask=shapes[mag(man)-1];
    for(int row=0;row<19;row++) {
        u16 r=mask[row], above=row?mask[row-1]:0, below=row<18?mask[row+1]:0;
        for(int col=0;col<16;col++) {
            int bit=0x8000>>col;
            if(!(r&bit)) continue;
            int edge=!(above & below & (r<<1) & (r>>1) & bit);
            int shine=!((above<<1)&bit) || (row==10 && mag(man)!=P);
            a->fb[(y+row)*320+x+col]=man>0?
                (edge?0x3186:shine?C_SILVER:C_WHITE):(edge?C_BLACK:shine?0x738e:0x2945);
        }
    }
}
static void text(AppAPI *a,int x,int y,const char *s) { a->draw_text(x,y,s,GREY,1); }
static void menu(AppAPI *a,int setup,int item,Options o) {
    a->clear(C_WHITE);
    int x=(320-(int)a->text_width("ChessCE",3))/2+10;
    a->draw_text(x,55,"ChessCE",GREY,3);
    a->draw_text(x+2,57,"ChessCE",GREY,3);
    piece(a,x+60,95,-K); piece(a,x+80,95,K);
    for(int i=0;i<3;i++) {
        int left=setup?85:121, y=126+12*i;
        if(item==i) { text(a,left,y,"\x10 "); left+=a->text_width("\x10 ",1); }
        text(a,left,y,setup?(i==0?"mode":i==1?"play as":"will start"):
             (i==0?"new game":i==1?"load game":"game setup"));
    }
    a->fill_rect(0,200,320,1,GREY);
    if(setup) {
        text(a,180,126,o.mode==HUMAN_CPU?"human v calc":o.mode==CPU_CPU?"calc v calc":"human v human");
        text(a,180,138,o.black?"black":"white");
        text(a,180,150,o.black_first?"black":"white");
        if(o.mode!=HUMAN_CPU) a->fill_rect(85,142,225,1,C_WHITE);
        a->draw_text_center(160,208,"these settings will only affect a new game",GREY,1);
        a->draw_text_center(160,224,"use the <> arrows to set",GREY,1);
    } else {
        a->draw_text_center(160,208,"inspired by chessce by matt waltz",GREY,1);
        a->draw_text_center(160,224,"thanks to h.g. muller for micro-max",GREY,1);
    }
}
static void box(AppAPI *a,int sq,u16 color) {
    a->draw_rect(15+26*(sq%8),15+26*(sq/8),25,25,color);
}
static void board(AppAPI *a,const Game *g,int state,int finished,int saving) {
    a->clear(C_WHITE);
    for(int i=0;i<=8;i++) {
        a->fill_rect(14,14+26*i,208,1,evo_rgb(143,106,64));
        a->fill_rect(14+26*i,14,1,209,evo_rgb(143,106,64));
    }
    for(int sq=0;sq<64;sq++) {
        int r=sq/8,c=sq%8,x=14+26*c,y=14+26*r;
        a->fill_rect(x+2,y+2,23,23,(r+c)&1?evo_rgb(190,121,81):evo_rgb(239,211,150));
        if(g->pos.cell[sq]) piece(a,x+5,y+4,g->pos.cell[sq]);
    }
    for(int i=0;i<8;i++) {
        char ch[2]={(char)('a'+i),0};
        text(a,23+i*26,227,ch); ch[0]='8'-i; text(a,3,23+i*26,ch);
    }
    int w=white(&g->pos);
    text(a,230,15,w?"white's turn":"black's turn");
    /* CE displays at least four decimal digits. */
    char steps[12]; int n=10; u32 v=g->steps; steps[n]=0;
    do { steps[--n]='0'+v%10; v/=10; } while(v || n>6);
    text(a,230,49,"steps - "); text(a,230+a->text_width("steps - ",1),49,steps+n);
    if(!finished && !cpu(g)) {
        box(a,g->cursor[w],C_RED);
        if(g->selected[w]>=0) box(a,g->selected[w],evo_rgb(255,32,85));
    }
    if(saving) a->draw_text(252,116,"save...",ALERT,1);
    else if(finished) a->draw_text(237,116,state==STALE?"draw":w?"black wins!":"white wins!",ALERT,1);
    else if(state==MATE || state==STALE || state==CHECK) {
        a->draw_text(252,116,state==STALE?"draw":"check!",ALERT,1);
        if(state!=CHECK) { text(a,252,140,"[mode]"); text(a,237,150,state==MATE?"checkmate":"stalemate"); }
    } else if(cpu(g)) a->draw_text(239,116,"thinking...",ALERT,1);
}

EVO_ENTRY {
    Options opt={0,0,0}; Game g;
    int page=HOME,home=1,item=0,state=PLAY;
    for(;;) {
        if(page<=SETUP) menu(api,page==SETUP,page==SETUP?item:home,opt);
        else board(api,&g,state,page==FINISH,0);
        api->present();
        int key;
        if(page==BOARD && state!=MATE && state!=STALE && cpu(&g)) {
            key=api->poll_key();
            if(key!=K_CLEAR && key!=K_DEL) key=computer(api,&g);
            if(!key) { state=status(&g.pos); continue; }
        } else key=api->wait_key();
        int select=key==K_ENTER || key==K_2ND;
        if(key==K_DEL) return 0; /* CE fast exit deliberately bypasses save */
        if(page==HOME) {
            if(key==K_CLEAR) return 0;
            if(key==K_UP || key==K_DOWN) home=(home+(key==K_UP?2:1))%3;
            if(select) {
                if(home==2) page=SETUP;
                else {
                    if(home==0 || !load(api,&g)) reset(&g,opt,api->ticks());
                    else opt=g.opt;
                    state=status(&g.pos); page=BOARD;
                }
            }
        } else if(page==SETUP) {
            if(select || key==K_CLEAR) page=HOME;
            else if(key==K_UP || key==K_DOWN) {
                if(opt.mode) item=key==K_DOWN?2:0;
                else item=(item+(key==K_UP?2:1))%3;
            } else if(key==K_LEFT || key==K_RIGHT) {
                if(item==0) opt.mode=(opt.mode+(key==K_LEFT?2:1))%3;
                if(item==1) opt.black^=1;
                if(item==2) opt.black_first^=1;
            }
        } else if(page==FINISH) {
            if(select || key==K_CLEAR) page=HOME;
        } else if(key==K_CLEAR) {
            board(api,&g,state,0,1); api->present();
            save(api,&g); page=HOME;
        } else if(state==MATE || state==STALE) {
            if(key==K_MODE) page=FINISH;
        } else {
            int w=white(&g.pos),sq=g.cursor[w],sel=g.selected[w];
            if(key==K_UP || key==K_DOWN) sq=(sq+(key==K_UP?56:8))%64;
            if(key==K_LEFT || key==K_RIGHT) sq=(sq&56)|((sq+(key==K_LEFT?7:1))&7);
            g.cursor[w]=sq;
            if(key==K_ALPHA) g.selected[w]=-1;
            if(select) {
                if(sel>=0 && play(&g,sel,sq)) state=status(&g.pos);
                else if(g.pos.cell[sq]*g.pos.side>0) g.selected[w]=sq;
            }
        }
    }
}
