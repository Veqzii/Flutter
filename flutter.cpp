/*
 * ═══════════════════════════════════════════════════════════════════
 *  FLUTTER — A Flappy Bird Clone
 *  C++ / SDL2 / SDL2_ttf
 *
 *  Features:
 *   • Classic flap gameplay with progressive difficulty
 *   • Coins between pipes — collect to spend in the Shop
 *   • Bird Skins shop  (5 unlockable birds)
 *   • Background Skins shop (5 unlockable worlds)
 *   • Power-ups: Shield, Slow-Mo, Magnet
 *   • Top-10 High Score table (persistent)
 *   • Combo multiplier — consecutive pipes = higher score
 *   • Day/night cycle on default background
 *   • Parallax scrolling clouds & ground
 *   • Particle death explosion
 *   • Screen shake on death
 *
 *  Build:
 *    g++ flutter.cpp -o flutter \
 *        $(sdl2-config --cflags --libs) -lSDL2_ttf \
 *        -std=c++ -O2
 * ═══════════════════════════════════════════════════════════════════
 */

#include <SDL2/SDL.h>
#include <SDL2/SDL_ttf.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

// ── Window ────────────────────────────────────────────────────────
static constexpr int W   = 480;
static constexpr int H   = 700;
static constexpr int FPS = 60;

// ── Save file ─────────────────────────────────────────────────────
static const char* SAVE_FILE = "flutter_save.dat";

// ── Colours ──────────────────────────────────────────────────────
struct Col { Uint8 r,g,b,a=255; };
static void setCol(SDL_Renderer* r, Col c){
    SDL_SetRenderDrawColor(r,c.r,c.g,c.b,c.a); }
static void fillRect(SDL_Renderer* r,int x,int y,int w,int h){
    SDL_Rect rc{x,y,w,h}; SDL_RenderFillRect(r,&rc); }
static void drawRect(SDL_Renderer* r,int x,int y,int w,int h){
    SDL_Rect rc{x,y,w,h}; SDL_RenderDrawRect(r,&rc); }
static void fillCircle(SDL_Renderer* r,int cx,int cy,int rad){
    for(int dy=-rad;dy<=rad;dy++)
        for(int dx=-rad;dx<=rad;dx++)
            if(dx*dx+dy*dy<=rad*rad)
                SDL_RenderDrawPoint(r,cx+dx,cy+dy);
}

// ── Text ──────────────────────────────────────────────────────────
static void drawText(SDL_Renderer* r, TTF_Font* f, const std::string& s,
                     Col c, int cx, int cy, bool centre=true){
    if(!f) return;
    SDL_Color sc{c.r,c.g,c.b,c.a};
    SDL_Surface* sf=TTF_RenderUTF8_Blended(f,s.c_str(),sc);
    if(!sf) return;
    SDL_Texture* tx=SDL_CreateTextureFromSurface(r,sf);
    SDL_FreeSurface(sf);
    if(!tx) return;
    int tw,th; SDL_QueryTexture(tx,nullptr,nullptr,&tw,&th);
    SDL_Rect dst{ centre?cx-tw/2:cx, centre?cy-th/2:cy, tw, th };
    SDL_RenderCopy(r,tx,nullptr,&dst);
    SDL_DestroyTexture(tx);
}

// ── High Scores ───────────────────────────────────────────────────
static constexpr int HS_N = 10;
struct HS { int score=0; char name[4]="---"; };
static std::array<HS,HS_N> g_hs;
static void sortHS(){ std::sort(g_hs.begin(),g_hs.end(),
    [](const HS&a,const HS&b){return a.score>b.score;}); }

// ── Save data ─────────────────────────────────────────────────────
struct SaveData {
    int  coins        = 0;
    int  totalCoins   = 0;   // ever collected
    int  birdSkin     = 0;
    int  bgSkin       = 0;
    bool birdOwned[6] = {true,false,false,false,false,false};
    bool bgOwned[6]   = {true,false,false,false,false,false};
    HS   scores[HS_N] = {};
    int  totalFlights = 0;
    int  bestScore    = 0;
};
static SaveData g_save;

static void loadSave(){
    std::ifstream f(SAVE_FILE,std::ios::binary);
    if(f) f.read(reinterpret_cast<char*>(&g_save),sizeof(SaveData));
    for(int i=0;i<HS_N;++i) g_hs[i]=g_save.scores[i];
    sortHS();
}
static void writeSave(){
    sortHS();
    for(int i=0;i<HS_N;++i) g_save.scores[i]=g_hs[i];
    std::ofstream f(SAVE_FILE,std::ios::binary);
    if(f) f.write(reinterpret_cast<const char*>(&g_save),sizeof(SaveData));
}
static bool isHigh(int s){ return s>g_hs[HS_N-1].score||g_hs[HS_N-1].score==0; }
static void insertScore(int s, const char* nm){
    int idx=HS_N-1;
    for(int i=0;i<HS_N;++i) if(g_hs[i].score<=s){idx=i;break;}
    for(int i=HS_N-1;i>idx;--i) g_hs[i]=g_hs[i-1];
    g_hs[idx].score=s;
    strncpy(g_hs[idx].name,nm,3); g_hs[idx].name[3]='\0';
    sortHS();
}

// ── Bird skin definitions ──────────────────────────────────────────
struct SkinDef { const char* name; Col body; Col wing; Col eye; Col beak; int price; };
static const SkinDef BIRDS[6]={
    {"Classic",  {255,200, 50},{255,160, 20},{255,255,255},{255,140, 20}, 0  },
    {"Sky Blue", { 80,180,255},{ 40,140,220},{255,255,255},{ 60,200,255},80  },
    {"Ruby",     {220, 60, 80},{180, 30, 50},{255,255,255},{240, 80, 40},120 },
    {"Emerald",  { 50,210,120},{ 30,170, 90},{255,255,255},{ 60,230,100},150 },
    {"Void",     { 60, 40,100},{ 90, 60,160},{200,180,255},{120, 80,200},200 },
    {"Rainbow",  {255,100,200},{200, 60,240},{255,255,255},{255,180, 60},300 },
};

// ── Background skin definitions ───────────────────────────────────
struct BgDef { const char* name; Col sky1; Col sky2; Col ground; Col pipe; int price; };
static const BgDef BGS[6]={
    {"Day",       { 80,180,240},{ 40,140,200},{ 80,160, 60},{100,180, 60},  0},
    {"Sunset",    {255,140, 60},{200, 80, 40},{150, 80, 40},{180, 80, 40}, 80},
    {"Night",     { 10, 10, 40},{  5,  5, 20},{ 30, 60, 30},{ 20, 60, 20},100},
    {"Candy",     {255,180,220},{255,140,200},{240,180,240},{255,120,200},140},
    {"Ocean",     {  0,180,200},{  0,120,160},{  0,140,100},{  0,160,120},180},
    {"Volcanic",  { 60, 20, 10},{ 30,  5,  5},{ 80, 40, 20},{100, 40, 10},250},
};

// ── Particles ─────────────────────────────────────────────────────
struct Particle{float x,y,vx,vy,life,maxLife; Col col; int sz;};
static std::vector<Particle> g_parts;
static void spawnBurst(float cx,float cy,Col c,int n=14){
    for(int i=0;i<n;++i){
        float a=(float)(rand()%360)*3.14159f/180.f;
        float sp=1.f+(rand()%4);
        g_parts.push_back({cx,cy,cosf(a)*sp,sinf(a)*sp,
            (float)(30+rand()%30),(float)60,c,2+(rand()%3)});
    }
}
static void updateParticles(){
    for(auto& p:g_parts){p.x+=p.vx;p.y+=p.vy;p.vy+=.12f;p.life--;}
    g_parts.erase(std::remove_if(g_parts.begin(),g_parts.end(),
        [](const Particle& p){return p.life<=0;}),g_parts.end());
}
static void drawParticles(SDL_Renderer* r){
    for(auto& p:g_parts){
        float a=p.life/p.maxLife;
        SDL_SetRenderDrawColor(r,p.col.r,p.col.g,p.col.b,(Uint8)(a*200));
        fillRect(r,(int)p.x,(int)p.y,p.sz,p.sz);
    }
    SDL_SetRenderDrawBlendMode(r,SDL_BLENDMODE_NONE);
}

// ── Cloud ─────────────────────────────────────────────────────────
struct Cloud{float x,y,spd; int w,h; Uint8 alpha;};
static std::vector<Cloud> g_clouds;
static void initClouds(){
    g_clouds.clear();
    for(int i=0;i<6;++i)
        g_clouds.push_back({(float)(rand()%W),(float)(40+rand()%200),
            .3f+.3f*(rand()%3),60+rand()%80,20+rand()%30,
            (Uint8)(80+rand()%80)});
}

// ── Coin ──────────────────────────────────────────────────────────
struct Coin{float x,y; bool collected=false; float anim=0;};

// ── Power-up ──────────────────────────────────────────────────────
enum class PUType{ SHIELD, SLOWMO, MAGNET };
struct PowerUp{float x,y; PUType type; bool collected=false; float anim=0;};

// ── Pipe ─────────────────────────────────────────────────────────
struct Pipe{float x; int gap; int topH; bool scored=false;};

// ════════════════════════════════════════════════════════════════
//  GAME
// ════════════════════════════════════════════════════════════════
enum class State{
    TITLE, PLAYING, DEAD, HS_ENTRY, HS_VIEW,
    SHOP_MAIN, SHOP_BIRD, SHOP_BG, PAUSED
};

struct Game{
    SDL_Window*   win=nullptr;
    SDL_Renderer* ren=nullptr;
    TTF_Font *fLg=nullptr,*fMd=nullptr,*fSm=nullptr,*fXs=nullptr;
    bool running=true;
    State state=State::TITLE;

    // Bird
    float bx=120,by=H/2.f,bvy=0;
    float bRot=0;
    bool  alive=true;
    int   wingFrame=0,wingTimer=0;

    // Physics
    static constexpr float GRAV    = 0.45f;
    static constexpr float FLAP_V  = -9.0f;
    static constexpr float PIPE_SP = 2.8f;

    // Pipes
    std::vector<Pipe>    pipes;
    float                pipeTimer=0;
    static constexpr int PIPE_W    = 64;
    static constexpr int PIPE_GAP  = 160;
    static constexpr int PIPE_INT  = 90; // frames between pipes

    // Coins / power-ups
    std::vector<Coin>    coins;
    std::vector<PowerUp> powerups;
    int  puSpawnTimer=0;

    // Score / combo
    int   score=0, combo=0, comboMax=0;
    int   sessionCoins=0;
    float comboTimer=0;

    // Active power-ups
    int   shieldTimer=0;
    int   slowMoTimer=0;
    int   magnetTimer=0;
    float speedScale=1.f;

    // Screen shake
    int shakeTimer=0;
    int shakeAmt=0;

    // Background scroll
    float groundX=0;
    float cloudX[6]={};
    float dayAngle=0;  // 0..2π day/night

    // Death / hs entry
    int   deadTimer=0;
    char  hsName[4]="AAA";
    int   hsCursor=0, hsChar=0;

    // Shop
    int   shopTab=0;   // 0=bird,1=bg
    int   shopSel=0;

    // Title blink
    int titleBlink=0;

    // Frame counter
    int frame=0;

    bool init();
    void cleanup();
    void run();
    void handleEvent(const SDL_Event& e);
    void update();
    void render();

    void startGame();
    void flap();
    void die();
    void spawnPipe();
    void spawnPowerUp(float x, float y);

    void drawBird(float x, float y, float rot, int skin, float alpha=1.f);
    void drawPipe(float x, int topH, int gap, int skin);
    void drawBackground();
    void drawHUD();
    void drawTitle();
    void drawDead();
    void drawHSEntry();
    void drawHSView();
    void drawShop();
    void drawPaused();
    void drawCoin(float x, float y, float anim, bool magnet);
    void drawPowerUp(float x, float y, float anim, PUType t);

    TTF_Font* tryFont(const char** paths, int pt);
};

// ── Font loading ──────────────────────────────────────────────────
TTF_Font* Game::tryFont(const char** paths, int pt){
    for(int i=0; paths[i]; ++i){
        TTF_Font* f=TTF_OpenFont(paths[i],pt);
        if(f) return f;
    }
    return nullptr;
}

bool Game::init(){
    SDL_Init(SDL_INIT_VIDEO);
    TTF_Init();
    srand((unsigned)time(nullptr));
    win=SDL_CreateWindow("FLUTTER",SDL_WINDOWPOS_CENTERED,SDL_WINDOWPOS_CENTERED,W,H,0);
    ren=SDL_CreateRenderer(win,-1,SDL_RENDERER_ACCELERATED|SDL_RENDERER_PRESENTVSYNC);
    SDL_SetRenderDrawBlendMode(ren,SDL_BLENDMODE_BLEND);

    const char* boldP[]={
        "/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf",
        "/usr/share/fonts/truetype/liberation/LiberationSans-Bold.ttf",
        "/Library/Fonts/Arial Bold.ttf",
        "/usr/share/fonts/truetype/freefont/FreeSansBold.ttf",nullptr};
    const char* regP[]={
        "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",
        "/usr/share/fonts/truetype/liberation/LiberationSans-Regular.ttf",
        "/Library/Fonts/Arial.ttf",
        "/usr/share/fonts/truetype/freefont/FreeSans.ttf",nullptr};

    fLg=tryFont(boldP,34); fMd=tryFont(boldP,22);
    fSm=tryFont(regP,16);  fXs=tryFont(regP,12);

    loadSave();
    initClouds();
    return true;
}

void Game::cleanup(){
    if(fLg) TTF_CloseFont(fLg); if(fMd) TTF_CloseFont(fMd);
    if(fSm) TTF_CloseFont(fSm); if(fXs) TTF_CloseFont(fXs);
    SDL_DestroyRenderer(ren); SDL_DestroyWindow(win);
    TTF_Quit(); SDL_Quit();
}

// ── Start game ────────────────────────────────────────────────────
void Game::startGame(){
    bx=120; by=H/2.f; bvy=0; bRot=0; alive=true;
    wingFrame=0; wingTimer=0;
    pipes.clear(); coins.clear(); powerups.clear(); g_parts.clear();
    pipeTimer=0; puSpawnTimer=300;
    score=0; combo=0; comboMax=0; sessionCoins=0;
    shieldTimer=0; slowMoTimer=0; magnetTimer=0;
    speedScale=1.f; deadTimer=0; comboTimer=0;
    shakeTimer=0; shakeAmt=0;
    state=State::PLAYING;
    ++g_save.totalFlights;
}

void Game::flap(){
    if(!alive) return;
    bvy=FLAP_V;
    // Wing animation
    wingFrame=1; wingTimer=8;
}

void Game::spawnPipe(){
    int minH=60, maxH=H-PIPE_GAP-100-60;
    int topH=minH+rand()%(maxH-minH);
    pipes.push_back({(float)W, PIPE_GAP, topH, false});

    // Coin in the middle of gap
    float coinY=topH+(PIPE_GAP/2.f);
    coins.push_back({(float)W+PIPE_W/2.f, coinY, false, 0.f});
}

void Game::spawnPowerUp(float x, float y){
    PUType t=(PUType)(rand()%3);
    powerups.push_back({x, y, t, false, 0.f});
}

void Game::die(){
    if(!alive) return;
    alive=false;
    shakeTimer=20; shakeAmt=8;
    spawnBurst(bx,by,BIRDS[g_save.birdSkin].body,20);
    if(score>g_save.bestScore) g_save.bestScore=score;
    g_save.coins+=sessionCoins;
    g_save.totalCoins+=sessionCoins;
    writeSave();
}

// ── Update ────────────────────────────────────────────────────────
void Game::update(){
    ++frame;
    updateParticles();

    // Clouds drift
    for(auto& c:g_clouds){ c.x-=c.spd; if(c.x+c.w<0) c.x=(float)W; }

    // Ground scroll
    groundX-=PIPE_SP*speedScale;
    if(groundX<-W) groundX=0;

    // Day cycle
    if(g_save.bgSkin==0) dayAngle+=0.0015f;

    if(state==State::TITLE){ titleBlink=(titleBlink+1)%60; return; }
    if(state!=State::PLAYING) return;

    // Screen shake
    if(shakeTimer>0) --shakeTimer;

    // Power-up timers
    float sp = slowMoTimer>0 ? 0.5f : 1.0f;
    speedScale=sp;
    if(shieldTimer>0) --shieldTimer;
    if(slowMoTimer>0) --slowMoTimer;
    if(magnetTimer>0) --magnetTimer;
    if(comboTimer>0) comboTimer-=sp;

    if(!alive){
        ++deadTimer;
        if(deadTimer>90){
            state=State::DEAD;
        }
        return;
    }

    // Bird physics
    bvy+=GRAV*sp;
    if(bvy>14.f) bvy=14.f;
    by+=bvy*sp;
    bRot=std::clamp(bvy*4.f,-30.f,90.f);

    // Wing
    if(wingTimer>0){ --wingTimer; if(wingTimer==0) wingFrame=0; }

    // Pipe spawn
    pipeTimer+=sp;
    if(pipeTimer>=PIPE_INT){ pipeTimer=0; spawnPipe(); }

    // Power-up spawn
    if(--puSpawnTimer<=0){
        puSpawnTimer=400+rand()%300;
        // Spawn near next pipe gap
        if(!pipes.empty()){
            auto& p=pipes.back();
            spawnPowerUp(p.x+PIPE_W+80, p.topH+(p.gap/2.f));
        }
    }

    // Move pipes
    for(auto& p:pipes){
        p.x-=PIPE_SP*sp;
        // Score
        if(!p.scored && p.x+PIPE_W < bx){
            p.scored=true;
            ++combo;
            if(combo>comboMax) comboMax=combo;
            comboTimer=90;
            int pts=1+(combo/5);
            score+=pts;
            if(score>g_save.bestScore) g_save.bestScore=score;
        }
    }
    pipes.erase(std::remove_if(pipes.begin(),pipes.end(),
        [](const Pipe& p){return p.x+64<0;}),pipes.end());

    // Move coins
    float magnetRange = magnetTimer>0 ? 120.f : 20.f;
    for(auto& c:coins){
        c.x-=PIPE_SP*sp;
        c.anim+=0.08f;
        if(!c.collected){
            float dx=bx-c.x, dy=by-c.y;
            if(magnetTimer>0 && sqrtf(dx*dx+dy*dy)<magnetRange){
                c.x+=dx*.15f; c.y+=dy*.15f;
            }
            if(fabsf(dx)<18 && fabsf(dy)<18){
                c.collected=true;
                ++sessionCoins;
                spawnBurst(c.x,c.y,{255,220,50},6);
            }
        }
    }
    coins.erase(std::remove_if(coins.begin(),coins.end(),
        [](const Coin& c){return c.x<-20;}),coins.end());

    // Move power-ups
    for(auto& pu:powerups){
        pu.x-=PIPE_SP*sp;
        pu.anim+=0.06f;
        if(!pu.collected){
            float dx=bx-pu.x, dy=by-pu.y;
            if(fabsf(dx)<20 && fabsf(dy)<20){
                pu.collected=true;
                if(pu.type==PUType::SHIELD)  shieldTimer=300;
                if(pu.type==PUType::SLOWMO)  slowMoTimer=240;
                if(pu.type==PUType::MAGNET)  magnetTimer=360;
                spawnBurst(pu.x,pu.y,{200,255,200},8);
            }
        }
    }
    powerups.erase(std::remove_if(powerups.begin(),powerups.end(),
        [](const PowerUp& p){return p.x<-20;}),powerups.end());

    // Collisions
    int bw=32,bh=26;
    // Floor / ceiling
    if(by+bh>=H-60 || by<0){
        if(shieldTimer>0){ shieldTimer=0; by=std::max(5.f,std::min(by,(float)(H-65))); bvy=-3; }
        else die();
        return;
    }
    // Pipes
    for(auto& p:pipes){
        if(bx+bw>p.x+4 && bx<p.x+PIPE_W-4){
            if(by<p.topH || by+bh>p.topH+p.gap){
                if(shieldTimer>0){ shieldTimer=0; }
                else { die(); return; }
            }
        }
    }
}

// ── Render ────────────────────────────────────────────────────────
void Game::render(){
    int sx=0,sy=0;
    if(shakeTimer>0){
        sx=(rand()%shakeAmt)-(shakeAmt/2);
        sy=(rand()%shakeAmt)-(shakeAmt/2);
    }
    SDL_RenderSetViewport(ren,nullptr);

    drawBackground();

    // Apply shake via viewport
    SDL_Rect vp{sx,sy,W,H};
    SDL_RenderSetViewport(ren,&vp);

    // Pipes
    for(auto& p:pipes) drawPipe(p.x,p.topH,p.gap,g_save.bgSkin);

    // Coins
    for(auto& c:coins) if(!c.collected) drawCoin(c.x,c.y,c.anim,magnetTimer>0);

    // Power-ups
    for(auto& pu:powerups) if(!pu.collected) drawPowerUp(pu.x,pu.y,pu.anim,pu.type);

    // Bird
    if(alive || deadTimer<30){
        float alpha = (!alive&&deadTimer>20) ? 1.f-(deadTimer-20)/10.f : 1.f;
        drawBird(bx,by,bRot,g_save.birdSkin,alpha);
    }

    // Shield aura
    if(shieldTimer>0){
        int pulse=(int)(128+sinf(frame*.2f)*60);
        SDL_SetRenderDrawColor(ren,80,180,255,(Uint8)pulse);
        SDL_SetRenderDrawBlendMode(ren,SDL_BLENDMODE_BLEND);
        fillCircle(ren,(int)bx+16,(int)by+13,26);
        SDL_SetRenderDrawBlendMode(ren,SDL_BLENDMODE_NONE);
    }

    drawParticles(ren);

    SDL_RenderSetViewport(ren,nullptr);
    drawHUD();

    if(state==State::TITLE)    drawTitle();
    if(state==State::DEAD)     drawDead();
    if(state==State::HS_ENTRY) drawHSEntry();
    if(state==State::HS_VIEW)  drawHSView();
    if(state==State::SHOP_BIRD||state==State::SHOP_BG) drawShop();
    if(state==State::PAUSED)   drawPaused();

    SDL_RenderPresent(ren);
}

// ── Draw Background ───────────────────────────────────────────────
void Game::drawBackground(){
    auto& bg=BGS[g_save.bgSkin];

    // Sky gradient (two rects)
    float t=(g_save.bgSkin==0)?(0.5f+0.5f*sinf(dayAngle)):0.5f;
    Col sky1=bg.sky1, sky2=bg.sky2;
    // Simple: top half sky1, bottom sky2
    setCol(ren,sky1); fillRect(ren,0,0,W,H/2);
    setCol(ren,sky2); fillRect(ren,0,H/2,W,H/2);

    // Night stars
    if(g_save.bgSkin==2||(g_save.bgSkin==0&&sinf(dayAngle)<0)){
        SDL_SetRenderDrawColor(ren,255,255,255,180);
        srand(42);
        for(int i=0;i<60;++i){
            int sx2=rand()%W, sy2=rand()%350;
            SDL_RenderDrawPoint(ren,sx2,sy2);
            SDL_RenderDrawPoint(ren,sx2+1,sy2);
        }
        srand((unsigned)time(nullptr));
    }

    // Clouds
    for(auto& c:g_clouds){
        SDL_SetRenderDrawColor(ren,255,255,255,c.alpha);
        SDL_SetRenderDrawBlendMode(ren,SDL_BLENDMODE_BLEND);
        fillRect(ren,(int)c.x,(int)c.y,c.w,c.h/2);
        fillRect(ren,(int)c.x+8,(int)c.y-c.h/3,c.w-16,c.h);
        SDL_SetRenderDrawBlendMode(ren,SDL_BLENDMODE_NONE);
    }

    // Ground
    setCol(ren,bg.ground);
    fillRect(ren,0,H-60,W,60);
    // Ground stripe
    Col gd2{(Uint8)std::max(0,bg.ground.r-20),(Uint8)std::max(0,bg.ground.g-20),(Uint8)std::max(0,bg.ground.b-20)};
    setCol(ren,gd2);
    fillRect(ren,0,H-60,W,8);
    // Scrolling ground dashes
    SDL_SetRenderDrawColor(ren,255,255,255,60);
    SDL_SetRenderDrawBlendMode(ren,SDL_BLENDMODE_BLEND);
    for(int i=0;i<10;++i){
        int xx=(int)(groundX+i*50)%W;
        fillRect(ren,xx,H-52,30,4);
    }
    SDL_SetRenderDrawBlendMode(ren,SDL_BLENDMODE_NONE);
}

// ── Draw Pipe ────────────────────────────────────────────────────
void Game::drawPipe(float x, int topH, int gap, int bgSkin){
    auto& bg=BGS[bgSkin];
    Col pc=bg.pipe;
    Col pc2{(Uint8)std::min(255,pc.r+30),(Uint8)std::min(255,pc.g+30),(Uint8)std::min(255,pc.b+30)};
    Col pcs{(Uint8)std::max(0,pc.r-20),(Uint8)std::max(0,pc.g-20),(Uint8)std::max(0,pc.b-20)};
    int xi=(int)x;

    // Top pipe body
    setCol(ren,pc); fillRect(ren,xi,0,PIPE_W,topH);
    // Top pipe highlight
    setCol(ren,pc2); fillRect(ren,xi+4,0,8,topH);
    // Top pipe cap
    setCol(ren,pcs); fillRect(ren,xi-6,topH-16,PIPE_W+12,16);
    setCol(ren,pc2); fillRect(ren,xi-2,topH-16,10,16);

    // Bottom pipe body
    int botY=topH+gap;
    setCol(ren,pc); fillRect(ren,xi,botY,PIPE_W,H-botY-60);
    setCol(ren,pc2); fillRect(ren,xi+4,botY,8,H-botY-60);
    // Bottom pipe cap
    setCol(ren,pcs); fillRect(ren,xi-6,botY,PIPE_W+12,16);
    setCol(ren,pc2); fillRect(ren,xi-2,botY,10,16);
}

// ── Draw Bird ────────────────────────────────────────────────────
void Game::drawBird(float bx, float by, float rot, int skin, float alpha){
    auto& s=BIRDS[skin];
    int ox=(int)bx, oy=(int)by;
    int a=(int)(alpha*255);

    // Body
    SDL_SetRenderDrawColor(ren,s.body.r,s.body.g,s.body.b,(Uint8)a);
    SDL_SetRenderDrawBlendMode(ren,alpha<1.f?SDL_BLENDMODE_BLEND:SDL_BLENDMODE_NONE);
    fillCircle(ren,ox+16,oy+13,14);

    // Wing (flapping)
    int wingOff = wingFrame==1 ? -5 : 2;
    SDL_SetRenderDrawColor(ren,s.wing.r,s.wing.g,s.wing.b,(Uint8)a);
    fillRect(ren,ox+4,oy+10+wingOff,14,8);

    // Eye white
    SDL_SetRenderDrawColor(ren,255,255,255,(Uint8)a);
    fillCircle(ren,ox+22,oy+9,5);
    // Pupil
    SDL_SetRenderDrawColor(ren,20,20,20,(Uint8)a);
    fillCircle(ren,ox+24,oy+9,3);
    // Shine
    SDL_SetRenderDrawColor(ren,255,255,255,(Uint8)a);
    SDL_RenderDrawPoint(ren,ox+25,oy+8);

    // Beak
    SDL_SetRenderDrawColor(ren,s.beak.r,s.beak.g,s.beak.b,(Uint8)a);
    fillRect(ren,ox+28,oy+12,10,5);
    fillRect(ren,ox+28,oy+17,10,4);

    // Tail
    SDL_SetRenderDrawColor(ren,s.wing.r,s.wing.g,s.wing.b,(Uint8)a);
    fillRect(ren,ox-4,oy+10,6,10);

    SDL_SetRenderDrawBlendMode(ren,SDL_BLENDMODE_NONE);
}

// ── Draw Coin ────────────────────────────────────────────────────
void Game::drawCoin(float x, float y, float anim, bool magnet){
    int pulse=(int)(4+sinf(anim)*3);
    int cx=(int)x, cy=(int)y;

    if(magnet){
        SDL_SetRenderDrawColor(ren,100,200,255,60);
        SDL_SetRenderDrawBlendMode(ren,SDL_BLENDMODE_BLEND);
        fillCircle(ren,cx,cy,30);
        SDL_SetRenderDrawBlendMode(ren,SDL_BLENDMODE_NONE);
    }

    // Outer ring
    SDL_SetRenderDrawColor(ren,200,160,20,255);
    fillCircle(ren,cx,cy,8+pulse/2);
    // Inner gold
    SDL_SetRenderDrawColor(ren,255,220,50,255);
    fillCircle(ren,cx,cy,6+pulse/2);
    // Shine
    SDL_SetRenderDrawColor(ren,255,255,200,200);
    fillCircle(ren,cx-2,cy-2,2);

    // Spin squish
    float sq=fabsf(sinf(anim));
    SDL_SetRenderDrawColor(ren,255,200,30,180);
    SDL_SetRenderDrawBlendMode(ren,SDL_BLENDMODE_BLEND);
    fillRect(ren,cx-(int)(8*sq),cy-8,
             (int)(16*sq),16);
    SDL_SetRenderDrawBlendMode(ren,SDL_BLENDMODE_NONE);
}

// ── Draw Power-up ────────────────────────────────────────────────
void Game::drawPowerUp(float x, float y, float anim, PUType t){
    int cx=(int)x, cy=(int)y;
    int bob=(int)(sinf(anim)*5);

    SDL_SetRenderDrawBlendMode(ren,SDL_BLENDMODE_BLEND);
    switch(t){
    case PUType::SHIELD:
        // Blue bubble
        SDL_SetRenderDrawColor(ren,80,180,255,60);
        fillCircle(ren,cx,cy+bob,16);
        SDL_SetRenderDrawColor(ren,80,180,255,220);
        for(int i=0;i<360;i+=15){
            float a=i*3.14159f/180.f;
            SDL_RenderDrawPoint(ren,cx+(int)(14*cosf(a)),cy+bob+(int)(14*sinf(a)));
        }
        break;
    case PUType::SLOWMO:
        // Yellow hourglass
        SDL_SetRenderDrawColor(ren,255,220,50,200);
        fillRect(ren,cx-8,cy+bob-12,16,8);
        fillRect(ren,cx-8,cy+bob+4,16,8);
        SDL_SetRenderDrawColor(ren,255,255,150,200);
        SDL_RenderDrawLine(ren,cx-8,cy+bob-4,cx+8,cy+bob+4);
        SDL_RenderDrawLine(ren,cx-8,cy+bob+4,cx+8,cy+bob-4);
        break;
    case PUType::MAGNET:
        // Red U-shape magnet
        SDL_SetRenderDrawColor(ren,255,80,80,220);
        fillRect(ren,cx-10,cy+bob-10,8,18);
        fillRect(ren,cx+2,cy+bob-10,8,18);
        fillRect(ren,cx-10,cy+bob-10,20,8);
        SDL_SetRenderDrawColor(ren,220,220,50,220);
        fillRect(ren,cx-10,cy+bob+4,8,4);
        fillRect(ren,cx+2,cy+bob+4,8,4);
        break;
    }
    SDL_SetRenderDrawBlendMode(ren,SDL_BLENDMODE_NONE);
}

// ── HUD ───────────────────────────────────────────────────────────
void Game::drawHUD(){
    if(state!=State::PLAYING && !(!alive&&deadTimer<90)) return;

    // Score (large, centre top)
    drawText(ren,fLg,std::to_string(score),{255,255,255},W/2,50);

    // Coins top-left
    setCol(ren,{255,220,50}); fillCircle(ren,24,24,9);
    setCol(ren,{255,240,100}); fillCircle(ren,22,22,4);
    drawText(ren,fSm,"x"+std::to_string(g_save.coins+(int)sessionCoins),
             {255,255,255},55,24,false);

    // Best
    drawText(ren,fXs,"BEST "+std::to_string(g_save.bestScore),
             {255,255,200,200},W-10,14,false);

    // Combo
    if(comboTimer>0 && combo>1){
        float a=std::min(1.f,comboTimer/30.f);
        Col cc={255,(Uint8)(140+combo*10>255?255:140+combo*10),50,(Uint8)(a*255)};
        SDL_SetRenderDrawBlendMode(ren,SDL_BLENDMODE_BLEND);
        drawText(ren,fMd,"x"+std::to_string(combo)+" COMBO!",cc,W/2,90);
        SDL_SetRenderDrawBlendMode(ren,SDL_BLENDMODE_NONE);
    }

    // Power-up indicators
    int puy=H-80;
    if(shieldTimer>0){
        SDL_SetRenderDrawColor(ren,80,180,255,180);
        fillRect(ren,10,puy,40*(shieldTimer/300),8);
        drawText(ren,fXs,"SHIELD",{80,180,255},12,puy-14,false);
        puy-=30;
    }
    if(slowMoTimer>0){
        SDL_SetRenderDrawColor(ren,255,220,50,180);
        fillRect(ren,10,puy,40*(slowMoTimer/240),8);
        drawText(ren,fXs,"SLOW",{255,220,50},12,puy-14,false);
        puy-=30;
    }
    if(magnetTimer>0){
        SDL_SetRenderDrawColor(ren,255,80,80,180);
        fillRect(ren,10,puy,40*(magnetTimer/360),8);
        drawText(ren,fXs,"MAGNET",{255,80,80},12,puy-14,false);
    }
}

// ── Title ─────────────────────────────────────────────────────────
void Game::drawTitle(){
    // Semi overlay
    SDL_SetRenderDrawColor(ren,0,0,0,120);
    SDL_SetRenderDrawBlendMode(ren,SDL_BLENDMODE_BLEND);
    fillRect(ren,60,80,W-120,520);
    SDL_SetRenderDrawBlendMode(ren,SDL_BLENDMODE_NONE);

    drawText(ren,fLg,"FLUTTER",{255,220,50},W/2,140);
    drawText(ren,fXs,"A FLAPPY BIRD CLONE",{200,200,200},W/2,178);

    // Preview bird
    drawBird(W/2.f-16,(float)(220+(int)(sinf(frame*.06f)*8)),
             sinf(frame*.06f)*15,g_save.birdSkin);

    if(titleBlink<40)
        drawText(ren,fMd,"TAP / SPACE TO PLAY",{255,255,255},W/2,310);

    drawText(ren,fSm,"[S] SHOP    [H] HIGH SCORES",{180,180,180},W/2,350);
    drawText(ren,fXs,"Collect coins in pipes • Buy skins in shop",{140,140,140},W/2,380);
    drawText(ren,fXs,"SHIELD  SLOW-MO  MAGNET power-ups appear mid-air",{140,140,140},W/2,400);

    // Best score
    drawText(ren,fSm,"BEST: "+std::to_string(g_save.bestScore),
             {255,220,50},W/2,440);
    drawText(ren,fXs,"coins: "+std::to_string(g_save.coins),
             {255,200,50},W/2,462);
}

// ── Dead ──────────────────────────────────────────────────────────
void Game::drawDead(){
    SDL_SetRenderDrawColor(ren,0,0,0,160);
    SDL_SetRenderDrawBlendMode(ren,SDL_BLENDMODE_BLEND);
    fillRect(ren,40,100,W-80,460);
    SDL_SetRenderDrawBlendMode(ren,SDL_BLENDMODE_NONE);

    drawText(ren,fLg,"GAME OVER",{255,80,80},W/2,160);
    drawText(ren,fMd,"SCORE: "+std::to_string(score),{255,255,255},W/2,215);
    drawText(ren,fSm,"BEST:  "+std::to_string(g_save.bestScore),{255,220,50},W/2,248);
    drawText(ren,fSm,"COINS: +"+std::to_string(sessionCoins),{255,220,50},W/2,278);
    drawText(ren,fSm,"COMBO: "+std::to_string(comboMax)+"x",{255,200,100},W/2,308);

    drawText(ren,fSm,"[SPACE] Play Again",{180,255,180},W/2,360);
    drawText(ren,fSm,"[H] High Scores",{180,180,255},W/2,390);
    drawText(ren,fSm,"[S] Shop",{255,220,150},W/2,420);
    drawText(ren,fXs,"[ESC] Menu",{150,150,150},W/2,450);
}

// ── HS Entry ─────────────────────────────────────────────────────
void Game::drawHSEntry(){
    SDL_SetRenderDrawColor(ren,0,0,0,200);
    SDL_SetRenderDrawBlendMode(ren,SDL_BLENDMODE_BLEND);
    fillRect(ren,0,0,W,H);
    SDL_SetRenderDrawBlendMode(ren,SDL_BLENDMODE_NONE);

    drawText(ren,fLg,"NEW HIGH SCORE!",{255,220,50},W/2,120);
    drawText(ren,fMd,std::to_string(score)+" points",{255,255,255},W/2,170);
    drawText(ren,fMd,"ENTER YOUR NAME:",{200,200,255},W/2,220);

    for(int i=0;i<3;++i){
        int x=W/2-60+i*60;
        bool act=(i==hsCursor);
        setCol(ren,act?Col{255,220,50}:Col{100,100,120});
        drawRect(ren,x-16,255,32,44);
        char tmp[2]={hsName[i],'\0'};
        drawText(ren,fLg,tmp,act?Col{255,220,50}:Col{255,255,255},x,273);
    }
    drawText(ren,fXs,"UP/DOWN: letter   RIGHT/ENTER: next",{150,150,150},W/2,330);
    drawText(ren,fXs,"ENTER on last letter to save",{150,150,150},W/2,348);
}

// ── HS View ───────────────────────────────────────────────────────
void Game::drawHSView(){
    SDL_SetRenderDrawColor(ren,0,0,0,210);
    SDL_SetRenderDrawBlendMode(ren,SDL_BLENDMODE_BLEND);
    fillRect(ren,0,0,W,H);
    SDL_SetRenderDrawBlendMode(ren,SDL_BLENDMODE_NONE);

    drawText(ren,fLg,"HIGH SCORES",{255,220,50},W/2,50);

    for(int i=0;i<HS_N;++i){
        if(g_hs[i].score<=0) continue;
        Col c=i==0?Col{255,220,50}:i<3?Col{200,220,255}:Col{180,180,180};
        std::string line="#"+std::to_string(i+1)
            +"  "+g_hs[i].name
            +"  "+std::to_string(g_hs[i].score);
        drawText(ren,fSm,line,c,W/2,100+i*46);
    }
    drawText(ren,fSm,"SPACE / ESC to return",{120,120,120},W/2,580);
}

// ── Shop ─────────────────────────────────────────────────────────
void Game::drawShop(){
    bool isBird=(state==State::SHOP_BIRD);
    SDL_SetRenderDrawColor(ren,10,10,30,230);
    SDL_SetRenderDrawBlendMode(ren,SDL_BLENDMODE_BLEND);
    fillRect(ren,0,0,W,H);
    SDL_SetRenderDrawBlendMode(ren,SDL_BLENDMODE_NONE);

    drawText(ren,fLg,"SHOP",{255,220,50},W/2,40);

    // Tab bar
    Col tBird = isBird?Col{255,220,50}:Col{120,120,140};
    Col tBg   = !isBird?Col{255,220,50}:Col{120,120,140};
    drawText(ren,fMd,"[1] BIRDS",tBird,W/4,80);
    drawText(ren,fMd,"[2] WORLDS",tBg,3*W/4,80);

    // Coin display
    setCol(ren,{255,220,50}); fillCircle(ren,30,H-30,9);
    drawText(ren,fSm,std::to_string(g_save.coins)+" coins",{255,220,50},W/2,H-30);

    int n = isBird?6:6;
    int cols=3, rows=2;
    int cw=(W-40)/cols, ch=200;
    int startY=110;

    for(int i=0;i<n;++i){
        int col=i%cols, row=i/cols;
        int cx2=20+col*cw+cw/2;
        int cy2=startY+row*ch+ch/2;
        int bw2=cw-10, bh2=ch-10;
        int bx2=cx2-bw2/2, by2=cy2-bh2/2;

        bool selected = isBird?(g_save.birdSkin==i):(g_save.bgSkin==i);
        bool owned    = isBird?g_save.birdOwned[i]:g_save.bgOwned[i];
        int  price    = isBird?BIRDS[i].price:BGS[i].price;
        bool canBuy   = !owned && g_save.coins>=price;

        // Box
        Col boxCol = selected?Col{255,220,50}:owned?Col{80,180,80}:canBuy?Col{80,80,120}:Col{50,50,60};
        setCol(ren,boxCol); drawRect(ren,bx2,by2,bw2,bh2);

        // Preview
        if(isBird)
            drawBird((float)(cx2-16),(float)(cy2-30),0.f,i);
        else{
            auto& bg=BGS[i];
            setCol(ren,bg.sky1); fillRect(ren,bx2+2,by2+2,bw2-4,(bh2-4)/2);
            setCol(ren,bg.ground); fillRect(ren,bx2+2,by2+2+(bh2-4)/2,bw2-4,(bh2-4)/2);
            setCol(ren,bg.pipe); fillRect(ren,bx2+bw2/2-8,by2+20,16,(bh2-24)/2);
        }

        // Name
        drawText(ren,fXs,isBird?BIRDS[i].name:BGS[i].name,{220,220,220},cx2,cy2+50);

        // Status
        if(owned && selected)
            drawText(ren,fXs,"EQUIPPED",{100,255,100},cx2,cy2+66);
        else if(owned)
            drawText(ren,fXs,"OWNED — [use]",{100,200,100},cx2,cy2+66);
        else
            drawText(ren,fXs,std::to_string(price)+"c",
                     canBuy?Col{255,220,50}:Col{150,100,100},cx2,cy2+66);
    }

    // Selection
    drawText(ren,fXs,"LEFT/RIGHT select  ENTER buy/equip  ESC back",
             {140,140,140},W/2,H-52);
    drawText(ren,fXs,"[1] Birds  [2] Worlds",{140,140,140},W/2,H-34);
}

// ── Paused ────────────────────────────────────────────────────────
void Game::drawPaused(){
    SDL_SetRenderDrawColor(ren,0,0,0,140);
    SDL_SetRenderDrawBlendMode(ren,SDL_BLENDMODE_BLEND);
    fillRect(ren,100,200,W-200,200);
    SDL_SetRenderDrawBlendMode(ren,SDL_BLENDMODE_NONE);
    drawText(ren,fLg,"PAUSED",{255,255,255},W/2,270);
    drawText(ren,fSm,"[P] Resume  [ESC] Menu",{180,180,180},W/2,320);
}

// ── Events ────────────────────────────────────────────────────────
void Game::handleEvent(const SDL_Event& e){
    if(e.type==SDL_QUIT){ running=false; return; }

    if(e.type==SDL_MOUSEBUTTONDOWN && state==State::PLAYING && alive) { flap(); return; }

    if(e.type==SDL_KEYDOWN){
        auto k=e.key.keysym.sym;

        // Universal
        if(k==SDLK_ESCAPE){
            if(state==State::PLAYING||state==State::PAUSED){state=State::TITLE;}
            else if(state==State::SHOP_BIRD||state==State::SHOP_BG){state=State::TITLE;}
            else if(state==State::HS_VIEW||state==State::DEAD){state=State::TITLE;}
            return;
        }

        if(state==State::TITLE){
            if(k==SDLK_SPACE||k==SDLK_RETURN||k==SDLK_UP) startGame();
            if(k==SDLK_h) state=State::HS_VIEW;
            if(k==SDLK_s){ state=State::SHOP_BIRD; shopSel=0; }
            return;
        }

        if(state==State::PLAYING){
            if(k==SDLK_SPACE||k==SDLK_UP) flap();
            if(k==SDLK_p) state=State::PAUSED;
            return;
        }

        if(state==State::PAUSED){
            if(k==SDLK_p||k==SDLK_RETURN) state=State::PLAYING;
            return;
        }

        if(state==State::DEAD){
            if(k==SDLK_SPACE||k==SDLK_RETURN) startGame();
            if(k==SDLK_h) state=State::HS_VIEW;
            if(k==SDLK_s){ state=State::SHOP_BIRD; shopSel=0; }
            return;
        }

        if(state==State::HS_ENTRY){
            if(k==SDLK_UP)  { hsName[hsCursor]='A'+(hsName[hsCursor]-'A'+1)%26; }
            if(k==SDLK_DOWN){ hsName[hsCursor]='A'+(hsName[hsCursor]-'A'+25)%26; }
            if(k==SDLK_LEFT && hsCursor>0) --hsCursor;
            if(k==SDLK_RIGHT||k==SDLK_RETURN){
                if(hsCursor<2) ++hsCursor;
                else{
                    insertScore(score,hsName); writeSave();
                    state=State::HS_VIEW;
                }
            }
            return;
        }

        if(state==State::HS_VIEW){
            if(k==SDLK_SPACE||k==SDLK_RETURN) state=State::TITLE;
            return;
        }

        // Shop
        if(state==State::SHOP_BIRD||state==State::SHOP_BG){
            bool bird=(state==State::SHOP_BIRD);
            if(k==SDLK_1){ state=State::SHOP_BIRD; shopSel=0; }
            if(k==SDLK_2){ state=State::SHOP_BG;   shopSel=0; }
            if(k==SDLK_LEFT && shopSel>0) --shopSel;
            if(k==SDLK_RIGHT&& shopSel<5) ++shopSel;
            if(k==SDLK_RETURN){
                int price=bird?BIRDS[shopSel].price:BGS[shopSel].price;
                bool& owned=bird?g_save.birdOwned[shopSel]:g_save.bgOwned[shopSel];
                if(owned){ // equip
                    if(bird) g_save.birdSkin=shopSel;
                    else     g_save.bgSkin=shopSel;
                } else if(g_save.coins>=price){
                    g_save.coins-=price; owned=true;
                    if(bird) g_save.birdSkin=shopSel;
                    else     g_save.bgSkin=shopSel;
                }
                writeSave();
            }
            return;
        }
    }
}

// ── Main loop ─────────────────────────────────────────────────────
void Game::run(){
    while(running){
        Uint32 t0=SDL_GetTicks();
        SDL_Event e;
        while(SDL_PollEvent(&e)) handleEvent(e);
        update();
        render();
        Uint32 dt=SDL_GetTicks()-t0;
        if(dt<1000u/FPS) SDL_Delay(1000/FPS-dt);
    }
}

// ── Main ─────────────────────────────────────────────────────────
int main(int,char**){
    Game g;
    if(!g.init()){ return 1; }
    g.run();
    writeSave();
    g.cleanup();
    return 0;
}
