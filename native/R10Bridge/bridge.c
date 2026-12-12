/* R10 bridge: no game addresses, no background VM calls, integer-only HLL ABI. */
#define _WIN32_WINNT 0x0601
#include <windows.h>

#define BUILD "r10-bridge-v1"
#define HISTORY 16
#define EXECUTING 4 /* Internal state; externally still pending until acknowledged. */
#define CARD_CAPABILITY 512
#define BATTLE_CAPABILITY 1024
#define CARD_CP932 2048
#define EXTRA_TREASURE_PICK_CAPABILITY 8192
#define ITEM_STAR_CAPABILITY 16384
#define TREASURE_FIND_CAPABILITY 32768
#define MAX_ITEM_STAR 999
#define EXTRA_TREASURE_PICK 20
#define TREASURE_FIND 25
#define CARD_PAGE_SIZE 32
#define CARD_CATALOG_SIZE (3*CARD_PAGE_SIZE)
#define CARD_OWNERSHIP_SIZE (8*CARD_PAGE_SIZE)
#define CARD_ROW_LIMIT 4096
#define CARD_TEXT_BYTES 64
#define CARD_KEY_SIZE (CARD_TEXT_BYTES*4+2)
#define REWARD_POOL_LIMIT 500
#define REWARD_VARIANT_LIMIT 10
#define REWARD_WEIGHT_SCALE 30
#define REWARD_VARIANT_RADIX (REWARD_VARIANT_LIMIT+1)
enum {
    REWARD_ENABLED, REWARD_BATCH_BEGIN, REWARD_BATCH_END, REWARD_BATCH_ARRAY,
    REWARD_FILTERED, REWARD_FALLBACK, REWARD_PROBE_BEGIN, REWARD_PROBE_ROLL,
    REWARD_PROBE_ACTIVE, REWARD_PROBE_END, REWARD_POOL_RESET, REWARD_POOL_ADD,
    REWARD_POOL_WEIGHT, REWARD_POOL_PICK
};
typedef struct { LONG key, cumulativeWeight; } RewardOutcome;
static struct {
    int ordinal, width, invalid, count, totalWeight;
    RewardOutcome outcomes[REWARD_POOL_LIMIT*REWARD_VARIANT_LIMIT];
} reward;

static void resetRewardSelection(void) {
    reward.ordinal=reward.width=reward.invalid=reward.count=reward.totalWeight=0;
}
enum { CARD_PAGE=10, CARD_INSPECT, CARD_GRANT, CARD_SET_STAR, CARD_CATALOG=21, CARD_OWNERSHIP, CARD_ITEM_STAR, CARD_SET_ITEM_STAR };
enum { CARD_SCENE_SCOPE=12, CARD_SCENE_READY=13, CARD_RESUME_CHECK=14, CARD_READY=15, CLAIM_ITEM_STAR, COMPLETE_ITEM_STAR };
enum { BATTLE_HP=14, BATTLE_AP_FULL, BATTLE_UNLIMITED_SKILLS, BATTLE_IMMUNITY, BATTLE_REPEAT, BATTLE_UNLIMITED_ACTIONS };
enum { BATTLE_FLAG, BATTLE_ENTER, BATTLE_LEAVE, BATTLE_AP, BATTLE_CLAIM_HP, BATTLE_HP_VALUE,
       BATTLE_FINISH_HP, BATTLE_TARGET_CHANGED, BATTLE_REFRESH_SELECTOR, BATTLE_RESUME };
typedef struct { LONG id, generation, enabled, state, kind, argument, argument2, context; DWORD submitted; } Command;
typedef struct {
    LONG index, flags;
    unsigned idLength, characterLength;
    unsigned char id[CARD_TEXT_BYTES], character[CARD_TEXT_BYTES];
} CardRow;
typedef struct {
    LONG total, count, partStart, star, exp, nextExp, maxStar;
    LONG effectiveItemStar;
    int invalid;
    char expected[CARD_KEY_SIZE];
    CardRow rows[CARD_CATALOG_SIZE];
    unsigned char owned[CARD_OWNERSHIP_SIZE];
} CardResult;
enum { FOOD, MEDAL, FRIENDSHIP, UNIT, RESOURCE_COUNT };
static struct {
    LONG values[RESOURCE_COUNT], commandId;
    int active, fields;
} dataSample;
typedef struct {
    DWORD pid, gameThreadId, heartbeat, frame, lastTick;
    LONG generation, phase, hpGuard, playerHp, playerHpMax, enemyHp, enemyHpMax;
    LONG scriptVersion, capabilities, loadKind, loadSlot, lastCompletedGeneration, lastLoadOutcome;
    LONG blockedHits, lastRequestedHp, lastCommandId, lastCommandState;
    LONG pendingId, nextId;
    LONG noDuplicateCards, cardBatch, cardBatchEnabled, filteredCards, fallbackCards;
    LONG foodRedraw, autoRedistribute, extraTreasurePick, treasureFind;
    LONG resourcesFull, dataReady, resources[RESOURCE_COUNT];
    LONG cardReady, cardContext, cardSceneDepth, cardScenesAtLoad, cardResumePending;
    LONG selector, controlEnabled, battleReady; DWORD battleTick;
    LONG battleVmContext, battleTarget, battleContext, battleRules, battleAp, battleApMax, battleRefresh;
    LONG battleResumePending;
    Command commands[HISTORY];
} State;
static State state;
static CardResult cardResults[HISTORY];
static CRITICAL_SECTION gate;
static volatile LONG initialized;
static char pipeName[80];
static DWORD WINAPI server(void *unused);

static char *put(char *p, const char *s) { while (*s) *p++ = *s++; return p; }
static char *number(char *p, LONG value) {
    char digits[12]; unsigned n = value < 0 ? 0u - (unsigned)value : (unsigned)value;
    unsigned at = 0; if (value < 0) *p++ = '-';
    do { digits[at++] = (char)('0' + n % 10); n /= 10; } while (n);
    while (at) *p++ = digits[--at]; return p;
}
static char *unsignedNumber(char *p, DWORD value) {
    char digits[12]; unsigned at=0;
    do { digits[at++]=(char)('0'+value%10);value/=10; } while(value);
    while(at)*p++=digits[--at];return p;
}
static int equal(const char *a, const char *b) {
    while (*a && *a == *b) { a++; b++; } return *a == *b;
}
static int bulkCardRead(LONG kind) { return kind==CARD_CATALOG || kind==CARD_OWNERSHIP; }
static int cardPage(LONG kind) { return kind==CARD_PAGE || bulkCardRead(kind); }
static int itemStarCommand(LONG kind) { return kind==CARD_ITEM_STAR || kind==CARD_SET_ITEM_STAR; }
static int cardCommand(LONG kind) { return (kind>=CARD_PAGE && kind<=CARD_SET_STAR) || bulkCardRead(kind) || itemStarCommand(kind); }
static LONG cardLimit(LONG kind) {
    return kind==CARD_CATALOG ? CARD_CATALOG_SIZE : kind==CARD_OWNERSHIP ? CARD_OWNERSHIP_SIZE : CARD_PAGE_SIZE;
}
static int battleToggle(LONG kind) { return kind>=BATTLE_AP_FULL && kind<=BATTLE_UNLIMITED_ACTIONS; }
static LONG capability(LONG kind) {
    if (kind==EXTRA_TREASURE_PICK) return EXTRA_TREASURE_PICK_CAPABILITY;
    if (kind==TREASURE_FIND) return TREASURE_FIND_CAPABILITY;
    if (itemStarCommand(kind)) return ITEM_STAR_CAPABILITY;
    return cardCommand(kind) ? CARD_CAPABILITY : kind==BATTLE_HP || battleToggle(kind) ? BATTLE_CAPABILITY :
        kind==1 ? 4 : kind==5 ? 32 : kind==6 ? 64 : kind==7 ? 128 : kind==8 || kind==9 ? 256 : 16;
}
static LONG featureCommand(const char *name) {
    if (equal(name,"ap_full")) return BATTLE_AP_FULL;
    if (equal(name,"unlimited_skills")) return BATTLE_UNLIMITED_SKILLS;
    if (equal(name,"status_immunity")) return BATTLE_IMMUNITY;
    if (equal(name,"repeat_actions")) return BATTLE_REPEAT;
    if (equal(name,"unlimited_actions")) return BATTLE_UNLIMITED_ACTIONS;
    if (equal(name,"extra_treasure_pick")) return EXTRA_TREASURE_PICK;
    if (equal(name,"treasure_find")) return TREASURE_FIND;
    return equal(name,"resources_full") ? 9 : equal(name,"no_duplicate_cards") ? 5 :
        equal(name,"food_redraw") ? 6 : equal(name,"auto_redistribute") ? 7 : equal(name,"hp_guard") ? 1 : 0;
}
static int battleSelection(const State *s) { return s->battleReady && GetTickCount()-s->battleTick<=250; }
static int battleAction(LONG kind) { return kind==3 || kind==4; }
static int staleBattleAction(const Command *c) {
    return battleAction(c->kind) && (!state.battleReady || c->context!=state.battleContext);
}
static void resetBattleSelection(void) {
    state.battleReady=0;
    state.battleAp=state.battleApMax=-1;
    state.battleRefresh=1;
}
static LONG dataFeature(const char *name) { return equal(name,"food") ? 1 : equal(name,"medal") ? 2 : equal(name,"friendship") ? 3 : equal(name,"unit") ? 4 : equal(name,"star") ? 5 : 0; }
static void copy(void *to, const void *from, unsigned n) {
    unsigned char *d = to; const unsigned char *s = from; while (n--) *d++ = *s++;
}
static void zero(void *to, unsigned n) { unsigned char *d = to; while (n--) *d++ = 0; }
static const char *commandState(LONG n) { return n == 1 || n == EXECUTING ? "queued" : n == 2 ? "applied" : n == 3 ? "rejected" : "none"; }
static char *prefix(char *p) { return put(p, "{\"ok\":true,\"protocol\":1,\"build\":\"" BUILD "\""); }
static char *field(char *p, const char *name, LONG value) { p = put(p,name); return number(p,value); }
static char *hexBytes(char *p,const unsigned char *bytes,unsigned length) {
    static const char hex[]="0123456789ABCDEF";
    for (unsigned i=0;i<length;i++) { *p++=hex[bytes[i]>>4]; *p++=hex[bytes[i]&15]; }
    return p;
}
static char *cardPayload(char *p,const Command *command,const CardResult *result,int japanese) {
    if (itemStarCommand(command->kind)) {
        p=field(p,",\"itemStar\":",result->star);
        return field(p,",\"effectiveItemStar\":",result->effectiveItemStar);
    }
    if (command->kind==CARD_OWNERSHIP) {
        p=field(p,",\"cardTotal\":",result->total);
        p=field(p,",\"cardStart\":",command->argument);
        p=put(p,",\"cardOwned\":\"");
        for (LONG i=0;i<result->count;i++) *p++=(char)('0'+result->owned[i]);
        return put(p,"\"");
    }
    if (japanese) p=field(p,",\"cardCodePage\":",932);
    p=field(p,",\"cardTotal\":",result->total);
    p=put(p,",\"cardRows\":[");
    for (LONG i=0;i<result->count;i++) {
        const CardRow *row=&result->rows[i];
        p=field(p,i ? ",{\"index\":" : "{\"index\":",row->index);
        p=field(p,",\"flags\":",row->flags);
        p=put(p,",\"idHex\":\""); p=hexBytes(p,row->id,row->idLength);
        p=put(p,"\",\"characterHex\":\""); p=hexBytes(p,row->character,row->characterLength);
        p=put(p,"\"}");
    }
    p=put(p,"]");
    if (!cardPage(command->kind)) {
        p=field(p,",\"star\":",result->star); p=field(p,",\"exp\":",result->exp);
        p=field(p,",\"nextExp\":",result->nextExp); p=field(p,",\"maxStar\":",result->maxStar);
    }
    return p;
}
static void errorResponse(char *out, const char *error) {
    char *p = put(out,"{\"ok\":false,\"protocol\":1,\"build\":\"" BUILD "\",\"error\":\"");
    p = put(p,error); p = put(p,"\"}\n"); *p = 0;
}

/* Strict bounded flat JSON: protocol fields are ASCII strings, booleans, integers. */
typedef struct {
    char op[32], feature[32], key[CARD_KEY_SIZE];
    LONG enabled, generation, id, action, argument, argument2, value, context;
    unsigned present;
} Request;
static void whitespace(const char **s) { while (**s == ' ' || **s == '\t' || **s == '\r' || **s == '\n') ++*s; }
static int string(const char **s, char *dest, unsigned capacity) {
    unsigned n = 0; if (*(*s)++ != '"') return 0;
    while (**s && **s != '"') {
        unsigned char c = (unsigned char)*(*s)++;
        if (c < 32 || c >= 127 || c == '\\' || n + 1 >= capacity) return 0;
        dest[n++] = (char)c;
    }
    if (**s != '"') return 0; ++*s; dest[n] = 0; return 1;
}
static int integer(const char **s, LONG *dest) {
    unsigned n = 0, digits = 0;
    if (**s < '0' || **s > '9') return 0;
    if (**s == '0' && (*s)[1] >= '0' && (*s)[1] <= '9') return 0;
    while (**s >= '0' && **s <= '9') {
        unsigned digit = (unsigned)(*(*s)++ - '0');
        if (++digits > 10 || n > 214748364u || (n == 214748364u && digit > 7)) return 0;
        n = n * 10 + digit;
    }
    *dest = (LONG)n; return 1;
}
static int literal(const char **s, const char *word) {
    const char *p=*s;
    while (*word) { if (*p++ != *word++) return 0; }
    *s=p; return 1;
}
static int parse(const char *s, Request *r) {
    zero(r,sizeof(*r)); whitespace(&s); if (*s++ != '{') return 0;
    for (;;) {
        char key[32]; unsigned mask; whitespace(&s);
        if (!string(&s,key,sizeof(key))) return 0;
        whitespace(&s); if (*s++ != ':') return 0; whitespace(&s);
        mask = equal(key,"op") ? 1 : equal(key,"feature") ? 2 : equal(key,"enabled") ? 4 : equal(key,"generation") ? 8 : equal(key,"id") ? 16 : equal(key,"action") ? 32 : equal(key,"argument") ? 64 : equal(key,"argument2") ? 128 : equal(key,"value") ? 256 : equal(key,"context") ? 512 : equal(key,"key") ? 1024 : 0;
        if (!mask || r->present & mask) return 0; r->present |= mask;
        if (mask == 1 || mask == 2) { if (!string(&s,mask == 1 ? r->op : r->feature,32)) return 0; }
        else if (mask == 1024) { if (!string(&s,r->key,sizeof(r->key))) return 0; }
        else if (mask == 4) {
            if (literal(&s,"true")) r->enabled=1;
            else if (literal(&s,"false")) r->enabled=0;
            else return 0;
        } else if (!integer(&s,mask == 8 ? &r->generation : mask == 16 ? &r->id : mask == 32 ? &r->action : mask == 64 ? &r->argument : mask == 256 ? &r->value : mask == 512 ? &r->context : &r->argument2)) return 0;
        whitespace(&s); if (*s == '}') { s++; break; } if (*s++ != ',') return 0;
    }
    whitespace(&s); return !*s && (r->present & 1);
}
static void respond(const char *input, char *out) {
    Request r; State snapshot; char *p; LONG id;
    if (!parse(input,&r)) { errorResponse(out,"invalid_request"); return; }
    int cardRequest=equal(r.op,"card"), hpRequest=equal(r.op,"set_battle_hp");
    if (cardRequest || hpRequest || equal(r.op,"set_feature") || equal(r.op,"action") || equal(r.op,"set_value")) {
        LONG kind=hpRequest ? BATTLE_HP : equal(r.op,"set_value") ? 8 : cardRequest || equal(r.op,"action") ? r.action : featureCommand(r.feature);
        if (cardRequest && (!cardCommand(kind) || r.present!=(1|8|32|64|128|512|1024) ||
            !r.context || r.argument>=CARD_ROW_LIMIT ||
            (itemStarCommand(kind) && (r.argument || r.argument2>MAX_ITEM_STAR)) ||
            (kind!=CARD_SET_STAR && kind!=CARD_SET_ITEM_STAR && r.argument2!=0) ||
            (cardPage(kind) || itemStarCommand(kind) ? r.key[0]!=0 : r.key[0]==0))) { errorResponse(out,"invalid_card_request"); return; }
        if (equal(r.op,"set_feature") && (r.present != 15 || !kind)) { errorResponse(out,"unsupported_feature"); return; }
        if (hpRequest) {
            if (r.present!=(1|8|64|256|512) || !r.context || r.argument>1 || !r.value) { errorResponse(out,"invalid_battle_hp"); return; }
            r.argument2=r.value;
        }
        if (kind==8) {
            r.argument=dataFeature(r.feature); r.argument2=r.value;
            if (r.present!=267 || !r.argument || (r.argument<=3 && r.value>3) || (r.argument==4 && r.value>999) ||
                (r.argument==5 && r.value!=10 && r.value!=40 && r.value!=80 && r.value!=200)) { errorResponse(out,"invalid_value"); return; }
        }
        if (equal(r.op,"action") && (r.present != 233 || kind<2 || kind>4 ||
            (kind==2 && (r.argument>9998 || r.argument2)) ||
            (kind==3 && (r.argument || r.argument2)) || (kind==4 && (r.argument>6 || r.argument2>1)))) { errorResponse(out,"invalid_action"); return; }
        EnterCriticalSection(&gate);
        if (state.scriptVersion!=1 || !(state.capabilities & capability(kind))) { LeaveCriticalSection(&gate); errorResponse(out,"script_hook_unavailable"); return; }
        if (r.generation != state.generation) { LeaveCriticalSection(&gate); errorResponse(out,"generation_mismatch"); return; }
        if (state.phase != 1 || GetTickCount()-state.lastTick > 2000) { LeaveCriticalSection(&gate); errorResponse(out,"game_not_ready"); return; }
        if (cardRequest && (!state.cardReady || r.context!=state.cardContext)) { LeaveCriticalSection(&gate); errorResponse(out,"card_context_changed"); return; }
        if ((kind==8 || (kind==9 && r.enabled)) && !state.dataReady) { LeaveCriticalSection(&gate); errorResponse(out,"data_not_ready"); return; }
        if (kind==8 && r.argument<=3 && state.resourcesFull) { LeaveCriticalSection(&gate); errorResponse(out,"resources_full_enabled"); return; }
        if (battleAction(kind) && !battleSelection(&state)) { LeaveCriticalSection(&gate); errorResponse(out,"battle_controls_unavailable"); return; }
        if (hpRequest && (state.battleVmContext<0 || !battleSelection(&state) || r.context!=state.battleContext)) {
            LeaveCriticalSection(&gate); errorResponse(out,"battle_context_changed"); return;
        }
        if (state.pendingId) { LeaveCriticalSection(&gate); errorResponse(out,"command_pending"); return; }
        if (state.nextId == 2147483647) { LeaveCriticalSection(&gate); errorResponse(out,"command_id_exhausted"); return; }
        id = ++state.nextId;
        Command *c = &state.commands[id % HISTORY];
        c->id=id; c->generation=r.generation; c->enabled=r.enabled; c->state=1;
        c->kind=kind; c->argument=r.argument; c->argument2=r.argument2; c->submitted=GetTickCount();
        c->context=battleAction(kind) ? state.battleContext : r.context;
        if (cardRequest) {
            CardResult *result=&cardResults[id % HISTORY];
            result->count=0; result->total=0; result->partStart=0; result->star=-1; result->exp=0;
            result->nextExp=0; result->maxStar=0; result->invalid=0;
            copy(result->expected,r.key,sizeof(result->expected));
        }
        state.pendingId=id; state.lastCommandId=id; state.lastCommandState=1;
        LeaveCriticalSection(&gate);
        p=prefix(out); p=field(p,",\"id\":",id); p=put(p,",\"state\":\"queued\"}\n"); *p=0; return;
    }
    if (equal(r.op,"get_command_result")) {
        if (r.present != 17 || r.id <= 0) { errorResponse(out,"invalid_request"); return; }
        static CardResult result; /* The pipe worker alone formats responses. */
        EnterCriticalSection(&gate); Command c = state.commands[r.id % HISTORY];
        if (c.id != r.id) { LeaveCriticalSection(&gate); errorResponse(out,"command_not_found"); return; }
        int hasCards=c.state==2 && cardCommand(c.kind), japanese=(state.capabilities & CARD_CP932)!=0;
        if (hasCards) copy(&result,&cardResults[r.id % HISTORY],sizeof(result));
        LeaveCriticalSection(&gate);
        p=prefix(out); p=field(p,",\"id\":",c.id); p=put(p,",\"state\":\""); p=put(p,commandState(c.state));
        p=put(p,"\""); if (c.state==3) p=put(p,",\"error\":\"action_unavailable_or_context_changed\"");
        if (hasCards) p=cardPayload(p,&c,&result,japanese);
        p=put(p,"}\n"); *p=0; return;
    }
    if (r.present != 1 || (!equal(r.op,"get_state") && !equal(r.op,"ping"))) { errorResponse(out,"unsupported_operation"); return; }
    EnterCriticalSection(&gate); copy(&snapshot,&state,sizeof(state)); LeaveCriticalSection(&gate);
    p=prefix(out); p=field(p,",\"pid\":",snapshot.pid); p=field(p,",\"gameThreadId\":",snapshot.gameThreadId);
    p=put(p,",\"heartbeat\":"); p=unsignedNumber(p,snapshot.heartbeat); p=put(p,",\"frame\":"); p=unsignedNumber(p,snapshot.frame);
    p=put(p,",\"heartbeatAgeMs\":"); p=unsignedNumber(p,GetTickCount()-snapshot.lastTick);
    p=field(p,",\"loadGeneration\":",snapshot.generation); p=field(p,",\"phase\":",snapshot.phase);
    p=field(p,",\"scriptVersion\":",snapshot.scriptVersion); p=field(p,",\"capabilities\":",snapshot.capabilities);
    int selection=battleSelection(&snapshot), ordinary=snapshot.battleVmContext>=0 && snapshot.phase==1;
    p=put(p,snapshot.scriptVersion==1 && (snapshot.capabilities & 16) ? ",\"battleActionsAvailable\":true" : ",\"battleActionsAvailable\":false");
    p=put(p,selection ? ",\"battleReady\":true" : ",\"battleReady\":false");
    p=put(p,ordinary ? ",\"ordinaryBattle\":true" : ",\"ordinaryBattle\":false");
    p=field(p,",\"battleContext\":",ordinary && selection ? snapshot.battleContext : 0);
    p=field(p,",\"battleRules\":",snapshot.battleRules);
    p=put(p,",\"ap\":"); p=ordinary && snapshot.battleAp>=0 ? number(p,snapshot.battleAp) : put(p,"null");
    p=put(p,",\"apMax\":"); p=ordinary && snapshot.battleApMax>0 ? number(p,snapshot.battleApMax) : put(p,"null");
    p=field(p,",\"loadKind\":",snapshot.loadKind); p=field(p,",\"loadSlot\":",snapshot.loadSlot);
    p=field(p,",\"lastCompletedGeneration\":",snapshot.lastCompletedGeneration); p=field(p,",\"lastLoadOutcome\":",snapshot.lastLoadOutcome);
    p=put(p,snapshot.noDuplicateCards ? ",\"noDuplicateCards\":true" : ",\"noDuplicateCards\":false");
    p=put(p,snapshot.foodRedraw ? ",\"foodRedraw\":true" : ",\"foodRedraw\":false");
    p=put(p,snapshot.autoRedistribute ? ",\"autoRedistribute\":true" : ",\"autoRedistribute\":false");
    p=put(p,snapshot.extraTreasurePick ? ",\"extraTreasurePick\":true" : ",\"extraTreasurePick\":false");
    p=put(p,snapshot.treasureFind ? ",\"treasureFind\":true" : ",\"treasureFind\":false");
    p=put(p,snapshot.resourcesFull ? ",\"resourcesFull\":true" : ",\"resourcesFull\":false");
    p=put(p,snapshot.dataReady ? ",\"dataReady\":true" : ",\"dataReady\":false");
    p=field(p,",\"cardContext\":",snapshot.cardReady ? snapshot.cardContext : 0);
    p=put(p,snapshot.capabilities & CARD_CAPABILITY ? ",\"cardBatchReadAvailable\":true" : ",\"cardBatchReadAvailable\":false");
    p=put(p,snapshot.capabilities & ITEM_STAR_CAPABILITY ? ",\"itemStarAvailable\":true" : ",\"itemStarAvailable\":false");
    p=field(p,",\"food\":",snapshot.resources[FOOD]); p=field(p,",\"medal\":",snapshot.resources[MEDAL]);
    p=field(p,",\"friendship\":",snapshot.resources[FRIENDSHIP]); p=field(p,",\"unit\":",snapshot.resources[UNIT]);
    p=field(p,",\"filteredCards\":",snapshot.filteredCards); p=field(p,",\"fallbackCards\":",snapshot.fallbackCards);
    p=put(p,snapshot.hpGuard ? ",\"hpGuard\":true" : ",\"hpGuard\":false");
    p=put(p,",\"playerHp\":"); p=snapshot.playerHp < 0 ? put(p,"null") : number(p,snapshot.playerHp);
    p=put(p,",\"playerHpMax\":"); p=snapshot.playerHpMax < 0 ? put(p,"null") : number(p,snapshot.playerHpMax);
    p=put(p,",\"enemyHp\":"); p=snapshot.enemyHp < 0 ? put(p,"null") : number(p,snapshot.enemyHp);
    p=put(p,",\"enemyHpMax\":"); p=snapshot.enemyHpMax < 0 ? put(p,"null") : number(p,snapshot.enemyHpMax);
    p=field(p,",\"blockedHits\":",snapshot.blockedHits); p=field(p,",\"lastRequestedHp\":",snapshot.lastRequestedHp);
    p=field(p,",\"lastCommandId\":",snapshot.lastCommandId); p=put(p,",\"lastCommandState\":\""); p=put(p,commandState(snapshot.lastCommandState));
    p=put(p,"\"}\n"); *p=0;
}
static int finishIo(HANDLE pipe, OVERLAPPED *o, BOOL immediate, DWORD *count, DWORD timeout) {
    if (immediate) return 1;
    if (GetLastError()!=ERROR_IO_PENDING) return 0;
    if (WaitForSingleObject(o->hEvent,timeout)!=WAIT_OBJECT_0) {
        CancelIoEx(pipe,o); GetOverlappedResult(pipe,o,count,TRUE); return 0;
    }
    return GetOverlappedResult(pipe,o,count,FALSE)!=0;
}
static DWORD WINAPI server(void *unused) {
    (void)unused;
    for (;;) {
        HANDLE pipe=CreateNamedPipeA(pipeName,PIPE_ACCESS_DUPLEX|FILE_FLAG_OVERLAPPED|FILE_FLAG_FIRST_PIPE_INSTANCE,
            PIPE_TYPE_BYTE|PIPE_READMODE_BYTE|PIPE_WAIT|PIPE_REJECT_REMOTE_CLIENTS,1,4096,4096,1000,NULL);
        if (pipe==INVALID_HANDLE_VALUE) return 1;
        OVERLAPPED o; zero(&o,sizeof(o)); o.hEvent=CreateEventA(NULL,TRUE,FALSE,NULL);
        if (!o.hEvent) { CloseHandle(pipe); return 2; }
        DWORD count=0; BOOL connected=ConnectNamedPipe(pipe,&o);
        DWORD connectError=connected ? 0 : GetLastError();
        if (connected || connectError==ERROR_PIPE_CONNECTED || (connectError==ERROR_IO_PENDING && finishIo(pipe,&o,FALSE,&count,INFINITE))) {
            /* A full card page contains at most two 64-byte hex fields per row. */
            static char output[CARD_CATALOG_SIZE*(4*CARD_TEXT_BYTES+96)+2048];
            char input[1024]; unsigned used=0; int complete=0,invalid=0;
            DWORD requestStarted=GetTickCount();
            while (used < sizeof(input)-1) {
                DWORD elapsed=GetTickCount()-requestStarted;
                if (elapsed>=1000) break;
                ResetEvent(o.hEvent); count=0;
                if (!finishIo(pipe,&o,ReadFile(pipe,input+used,sizeof(input)-1-used,&count,&o),&count,1000-elapsed) || !count) break;
                unsigned start=used; used+=count;
                for (unsigned i=start;i<used;i++) {
                    if (!input[i]) invalid=1;
                    if (input[i]=='\n') { used=i; complete=1; break; }
                }
                if (complete) break;
            }
            if (complete) {
                input[used]=0;
                if (invalid) errorResponse(output,"invalid_request"); else respond(input,output);
                unsigned n=0; while(output[n])n++;
                ResetEvent(o.hEvent); count=0;
                if (finishIo(pipe,&o,WriteFile(pipe,output,n,&count,&o),&count,1000) && count==n) {
                    /* Give the peer time to consume the line and close; never block the game thread. */
                    DWORD until=GetTickCount();
                    while (GetTickCount()-until<1000) {
                        if (!PeekNamedPipe(pipe,NULL,0,NULL,NULL,NULL)) break;
                        Sleep(1);
                    }
                }
            }
        }
        CancelIoEx(pipe,NULL); DisconnectNamedPipe(pipe); CloseHandle(o.hEvent); CloseHandle(pipe);
    }
}
int __cdecl Tick(int marker,int a,int b) {
    if (InterlockedCompareExchange(&initialized,1,0)==0) {
        HMODULE module=NULL;
        if (!GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_PIN,(const char *)&Tick,&module)) { InterlockedExchange(&initialized,-1); return -1; }
        InitializeCriticalSection(&gate);
        state.cardBatch=-1;
        state.pid=GetCurrentProcessId(); state.gameThreadId=GetCurrentThreadId();
        state.playerHp=state.playerHpMax=state.enemyHp=state.enemyHpMax=-1;
        char *p=put(pipeName,"\\\\.\\pipe\\R10Bridge."); p=number(p,state.pid); *p=0;
        HANDLE thread=CreateThread(NULL,0,server,NULL,0,NULL);
        if (!thread) { InterlockedExchange(&initialized,-1); return -2; }
        CloseHandle(thread); InterlockedExchange(&initialized,2);
    }
    if (initialized != 2 || GetCurrentThreadId()!=state.gameThreadId) return -3;
    EnterCriticalSection(&gate);
    state.heartbeat++; state.lastTick=GetTickCount();
    if (marker==0) {
        state.dataReady=dataSample.active=0; state.cardReady=0; state.cardBatch=-1; state.cardBatchEnabled=0; state.scriptVersion=a; state.capabilities=b;
        resetRewardSelection();
        state.cardSceneDepth=state.cardScenesAtLoad=state.cardResumePending=0;
        state.battleResumePending=0;
        state.controlEnabled=0; state.battleVmContext=-1; resetBattleSelection();
    }
    else if (marker==1) { state.frame++; if (state.phase==0) state.phase=1; }
    else if (marker==2) {
        state.dataReady=dataSample.active=0; state.cardReady=0;
        state.cardScenesAtLoad=state.cardSceneDepth;
        state.cardBatch=-1; state.cardBatchEnabled=0;
        resetRewardSelection();
        state.generation++; state.phase=2; state.loadKind=a; state.loadSlot=b; state.lastLoadOutcome=0;
        state.playerHp=state.playerHpMax=state.enemyHp=state.enemyHpMax=-1;
        state.battleResumePending=0;
        state.controlEnabled=0; state.battleVmContext=-1; resetBattleSelection();
    } else if (marker==3 && state.phase==2 && state.loadKind==a) {
        // Resume restores the saved stack without executing the scene enter hooks.
        state.cardResumePending=a==2;
        state.battleResumePending=a==2 && state.battleVmContext<0;
        if (!state.cardResumePending) state.cardSceneDepth-=state.cardScenesAtLoad;
        state.cardScenesAtLoad=0;
        state.phase=1; state.lastCompletedGeneration=state.generation; state.lastLoadOutcome=1;
    } else if (marker==4 && state.phase==2 && state.loadKind==a) {
        state.cardScenesAtLoad=0; state.phase=0; state.lastLoadOutcome=2;
    }
    else if (marker==10) { state.playerHp=a; state.playerHpMax=b; }
    else if (marker==11) { state.enemyHp=a; state.enemyHpMax=b; }
    else if (marker==12) { state.playerHp=state.playerHpMax=state.enemyHp=state.enemyHpMax=-1; }
    else if (marker==20) {
        if (!b || state.selector!=a) resetBattleSelection();
        state.selector=a; state.controlEnabled=b;
    }
    if (marker==1 && state.pendingId) {
        Command *c=&state.commands[state.pendingId % HISTORY];
        if (c->generation!=state.generation || state.phase!=1 || state.scriptVersion!=1 || !(state.capabilities & capability(c->kind)) || (c->state!=EXECUTING && GetTickCount()-c->submitted>3000)) c->state=3;
        else if (c->kind==5) { state.noDuplicateCards=c->enabled; c->state=2; }
        else if (c->kind==6) { state.foodRedraw=c->enabled; c->state=2; }
        else if (c->kind==7) { state.autoRedistribute=c->enabled; c->state=2; }
        else if (c->kind==EXTRA_TREASURE_PICK) { state.extraTreasurePick=c->enabled; c->state=2; }
        else if (c->kind==TREASURE_FIND) { state.treasureFind=c->enabled; c->state=2; }
        else if (c->kind==9 && !c->enabled) { state.resourcesFull=0; c->state=2; }
        else if (c->kind==1 && state.scriptVersion==1 && (state.capabilities & 4)) { state.hpGuard=c->enabled; c->state=2; }
        else if (battleToggle(c->kind)) {
            LONG bit=1L<<(c->kind-BATTLE_AP_FULL);
            if (c->enabled) state.battleRules|=bit; else state.battleRules&=~bit;
            state.battleRefresh=1; c->state=2;
        }
        else if (staleBattleAction(c)) c->state=3;
        else if (c->kind==BATTLE_HP && c->state==1 &&
            (state.battleVmContext<0 || !state.battleReady || c->context!=state.battleContext)) c->state=3;
        if (c->state!=1 && c->state!=EXECUTING) { state.lastCommandState=c->state; state.pendingId=0; }
    }
    LONG result=state.generation; LeaveCriticalSection(&gate); return result;
}
/* Script-only integer ABI. Commands are consumed exclusively on the game thread. */
int __cdecl Control(int op,int a,int b) {
    LONG result=0;
    if (initialized!=2 || GetCurrentThreadId()!=state.gameThreadId) return 0;
    EnterCriticalSection(&gate);
    Command *c=state.pendingId ? &state.commands[state.pendingId % HISTORY] : NULL;
    if (op==4) result=state.selector==a && state.controlEnabled;
    else if (op==5) {
        if (!a) resetBattleSelection();
        else {
            if (!state.battleReady || state.battleTarget!=b) {
                if (state.battleContext<2147483647) state.battleContext++;
                else { resetBattleSelection(); LeaveCriticalSection(&gate); return 0; }
            }
            state.battleReady=1; state.battleTarget=b; state.battleTick=GetTickCount();
        }
    }
    else if (c && (c->state==1 || c->state==EXECUTING) && c->kind>=2 && c->kind<=4) {
        /* A frame can stall after Tick. Check the deadline at dispatch, before
           exposing the action. Older scripts probe with a=0 and compare the
           kind themselves, so never expire between that probe and its reads. */
        if (c->generation!=state.generation || state.phase!=1 || state.scriptVersion!=1 ||
            !(state.capabilities & capability(c->kind)) || staleBattleAction(c) ||
            (c->state==1 && op==0 && GetTickCount()-c->submitted>3000)) {
            c->state=3; state.lastCommandState=c->state; state.pendingId=0;
        }
        else if (op==0 && (!a || a==c->kind)) {
            if (a) c->state=EXECUTING;
            result=c->kind;
        }
        else if (op==1) result=c->argument;
        else if (op==2) result=c->argument2;
        else if (op==3) {
            c->state=a ? 2 : 3; state.lastCommandState=c->state; state.pendingId=0;
            if (a && c->kind>=3) { state.controlEnabled=0; resetBattleSelection(); }
        }
    }
    LeaveCriticalSection(&gate); return result;
}

int __cdecl Battle(int op,int a,int b) {
    if (initialized!=2 || GetCurrentThreadId()!=state.gameThreadId) return 0;
    EnterCriticalSection(&gate);
    LONG result=0;
    if (state.scriptVersion==1 && (state.capabilities & BATTLE_CAPABILITY)) {
        if (op==BATTLE_ENTER || op==BATTLE_LEAVE) {
            state.battleVmContext=op==BATTLE_ENTER ? a : -1;
            state.battleResumePending=0;
            state.controlEnabled=0;
            resetBattleSelection();
        } else if (op==BATTLE_RESUME && state.phase==1 && state.battleResumePending) {
            if (a==-1) result=1;
            else if (a>=0 && b>=0) {
                // The restored SceneBattle callback verified the live context and selector.
                state.battleResumePending=0;
                state.battleVmContext=a;
                state.selector=b;
                state.controlEnabled=0;
                resetBattleSelection();
                result=1;
            }
        } else if (op==BATTLE_FINISH_HP && state.pendingId) {
            Command *c=&state.commands[state.pendingId % HISTORY];
            if (c->kind==BATTLE_HP && c->state==EXECUTING) {
                /* Setter callbacks can leave the battle before readback. Release the slot either way. */
                int valid=state.phase==1 && state.battleVmContext>=0 && state.battleReady &&
                    c->generation==state.generation && c->context==state.battleContext;
                c->state=valid && a==c->argument2 ? 2 : 3;
                state.lastCommandState=c->state; state.pendingId=0;
            }
        } else if (state.phase==1 && state.battleVmContext>=0) {
            if (op==BATTLE_FLAG) result=b==state.battleVmContext && (!a || (state.battleRules & a));
            else if (op==BATTLE_TARGET_CHANGED && a==state.battleVmContext) resetBattleSelection();
            else if (op==BATTLE_AP) { state.battleAp=a; state.battleApMax=b; }
            else if (op==BATTLE_REFRESH_SELECTOR) { result=state.battleRefresh; state.battleRefresh=0; }
            else if (state.pendingId) {
                Command *c=&state.commands[state.pendingId % HISTORY];
                if (c->kind==BATTLE_HP && c->generation==state.generation) {
                    if (op==BATTLE_CLAIM_HP && c->state==1 && state.battleReady &&
                        c->context==state.battleContext && GetTickCount()-c->submitted<=3000) {
                        c->state=EXECUTING; result=c->argument+1;
                    } else if (op==BATTLE_HP_VALUE && c->state==EXECUTING &&
                        state.battleReady && c->context==state.battleContext) result=c->argument2;
                }
            }
        }
    }
    LeaveCriticalSection(&gate); return result;
}
/* Only call this export from a damage-specific script wrapper, never initialization setters. */
int __cdecl FilterHp(int side,int oldHp,int requestedHp) {
    int result=requestedHp;
    if (initialized!=2 || GetCurrentThreadId()!=state.gameThreadId) return result;
    EnterCriticalSection(&gate);
    if (state.scriptVersion==1 && (state.capabilities & 4) && state.phase==1 && state.hpGuard && side==0 && oldHp>0 && requestedHp<oldHp) {
        result=oldHp; state.blockedHits++; state.lastRequestedHp=requestedHp;
    }
    LeaveCriticalSection(&gate); return result;
}
BOOL WINAPI DllMain(HINSTANCE instance,DWORD reason,LPVOID reserved) { (void)instance;(void)reason;(void)reserved;return TRUE; }

int __cdecl Feature(int kind,int a,int b) {
    (void)a; (void)b;
    if (initialized!=2 || GetCurrentThreadId()!=state.gameThreadId) return 0;
    EnterCriticalSection(&gate);
    int result=state.phase==1 && state.scriptVersion==1 && (state.capabilities & capability(kind)) &&
        ((kind==6 && state.foodRedraw) || (kind==7 && state.autoRedistribute) ||
         (kind==EXTRA_TREASURE_PICK && state.extraTreasurePick) || (kind==TREASURE_FIND && state.treasureFind));
    LeaveCriticalSection(&gate); return result;
}

/* Claim once on the game thread. The pending slot pins immutable arguments until acknowledgement;
   its queue deadline must never substitute zero while the synchronous AIN setter is executing. */
int __cdecl Data(int op,int a,int b) {
    (void)b;
    if (initialized!=2 || GetCurrentThreadId()!=state.gameThreadId) return 0;
    EnterCriticalSection(&gate);
    LONG result=0;
    Command *c=state.pendingId ? &state.commands[state.pendingId % HISTORY] : NULL;
    int ready=state.phase==1 && state.scriptVersion==1 && (state.capabilities & 256);
    /* Data(6,0) starts a sample, not an invalidation. The pipe keeps the last
       complete snapshot until the game publishes all four values or aborts. */
    if (!ready || (op==2 && !a)) state.dataReady=dataSample.active=0;
    else if (op==6 && !a) {
        dataSample.active=1; dataSample.fields=0;
        dataSample.commandId=state.pendingId;
    } else if (op==6) {
        state.dataReady=dataSample.active && dataSample.fields==(1<<RESOURCE_COUNT)-1;
        if (state.dataReady) copy(state.resources,dataSample.values,sizeof(state.resources));
        dataSample.active=0;
    } else if (op==7) result=state.resourcesFull;
    else if (dataSample.active && op>=10 && op<10+RESOURCE_COUNT) {
        dataSample.values[op-10]=a; dataSample.fields|=1<<(op-10);
    }
    if (c && (c->state==1 || c->state==EXECUTING) && (c->kind==8 || c->kind==9)) {
        int valid=ready && c->generation==state.generation && (c->state==EXECUTING || GetTickCount()-c->submitted<=3000);
        if (!valid) { c->state=3; state.lastCommandState=3; state.pendingId=0; }
        /* The pump checks kinds in sequence. A request arriving after the
           first check belongs to the next pump and must stay unclaimed. */
        else if (op==0 && (!dataSample.active || dataSample.commandId==c->id)) {
            c->state=EXECUTING; result=c->kind==9 ? 6 : c->argument;
        }
        else if (op==1 && c->state==EXECUTING) result=c->argument2;
        else if (op==2) {
            c->state=a ? 2 : 3;
            if (a && c->kind==9) state.resourcesFull=c->enabled;
            state.lastCommandState=c->state; state.pendingId=0;
        }
    }
    LeaveCriticalSection(&gate); return result;
}

int __cdecl Cards(int op,int a,int b) {
    if (initialized!=2 || GetCurrentThreadId()!=state.gameThreadId) return 0;
    EnterCriticalSection(&gate);
    LONG result=0;
    int enabled=state.cardBatchEnabled && state.cardBatch>=0;
    if (op==REWARD_ENABLED) result=enabled;
    else if (op==REWARD_BATCH_BEGIN) {
        resetRewardSelection();
        state.cardBatch=a; state.cardBatchEnabled=state.noDuplicateCards && (state.capabilities & 32);
    } else if (op==REWARD_BATCH_END) {
        resetRewardSelection();
        state.cardBatch=-1; state.cardBatchEnabled=0;
    } else if (op==REWARD_BATCH_ARRAY) result=state.cardBatch;
    else if (op==REWARD_FILTERED) state.filteredCards++;
    else if (op==REWARD_FALLBACK) state.fallbackCards++;
    else if (enabled) {
        if (op==REWARD_PROBE_BEGIN && !reward.ordinal && a>=1 && a<=REWARD_VARIANT_LIMIT) {
            reward.ordinal=a; reward.width=reward.invalid=0; result=1;
        } else if (op==REWARD_PROBE_ROLL && reward.ordinal) {
            // One bounded roll per name in the pinned converters. Never call
            // the real RNG while resolving a specific outcome.
            if (reward.width || a<1 || a>REWARD_VARIANT_LIMIT || REWARD_WEIGHT_SCALE%a || reward.ordinal>a) {
                reward.invalid=1; result=1;
            } else {
                reward.width=a; result=reward.ordinal;
            }
        } else if (op==REWARD_PROBE_ACTIVE) result=reward.ordinal!=0;
        else if (op==REWARD_PROBE_END && reward.ordinal) {
            int width=reward.width ? reward.width : 1;
            if (!reward.invalid && reward.ordinal<=width) result=width;
            reward.ordinal=reward.width=reward.invalid=0;
        } else if (op==REWARD_POOL_RESET && !reward.ordinal) {
            reward.count=reward.totalWeight=0; result=1;
        } else if (op==REWARD_POOL_ADD && !reward.ordinal && a>=REWARD_VARIANT_RADIX+1 &&
                   a/REWARD_VARIANT_RADIX<=REWARD_POOL_LIMIT && a%REWARD_VARIANT_RADIX &&
                   b>=1 && b<=REWARD_WEIGHT_SCALE && reward.totalWeight<=REWARD_POOL_LIMIT*REWARD_WEIGHT_SCALE-b &&
                   reward.count<REWARD_POOL_LIMIT*REWARD_VARIANT_LIMIT) {
            reward.totalWeight+=b;
            reward.outcomes[reward.count++]=(RewardOutcome){a,reward.totalWeight};
        } else if (op==REWARD_POOL_WEIGHT) result=reward.totalWeight;
        else if (op==REWARD_POOL_PICK && reward.count) {
            int lo=0, hi=reward.count-1;
            if (a<1) a=1;
            if (a>reward.totalWeight) a=reward.totalWeight;
            while (lo<hi) {
                int mid=lo+(hi-lo)/2;
                if (a<=reward.outcomes[mid].cumulativeWeight) hi=mid;
                else lo=mid+1;
            }
            result=reward.outcomes[lo].key;
        }
    }
    LeaveCriticalSection(&gate); return result;
}

static void cardText(CardResult *result,unsigned char *bytes,unsigned *length,int value) {
    unsigned count=value>255 ? 2u : 1u;
    if (value< -128 || value>65535 || !(value&255) || *length+count>CARD_TEXT_BYTES) {
        result->invalid=1; return;
    }
    // The supported System43 VM packs a double-byte C_REF result with its lead byte high.
    if (count==2) bytes[(*length)++]=(unsigned char)((unsigned)value>>8);
    bytes[(*length)++]=(unsigned char)value;
}

/* The AIN copies character units, never a VM string handle. The original card and
   character IDs are matched against the displayed row before a mutation starts. */
int __cdecl CardEdit(int op,int a,int b) {
    if (initialized!=2 || GetCurrentThreadId()!=state.gameThreadId) return 0;
    EnterCriticalSection(&gate);
    LONG reply=0;
    Command *c=state.pendingId ? &state.commands[state.pendingId % HISTORY] : NULL;
    int hasCards=state.scriptVersion==1 && (state.capabilities & CARD_CAPABILITY);
    int available=state.phase==1 && hasCards;
    if (op==CARD_SCENE_SCOPE && hasCards) {
        if (a==1 && state.cardSceneDepth<2147483647) {
            ++state.cardSceneDepth;
            state.cardReady=0;
        } else if (a==-1 && state.cardSceneDepth>0) {
            --state.cardSceneDepth;
            if (state.cardScenesAtLoad>state.cardSceneDepth) state.cardScenesAtLoad=state.cardSceneDepth;
        }
    } else if (op==CARD_RESUME_CHECK && available && state.cardResumePending) {
        if (a==0) reply=1;
        else if (a==1) {
            // The game thread verified that no protected scene frame remains.
            state.cardResumePending=0;
            state.cardSceneDepth=0;
        }
    } else if (op==0 || op==CARD_SCENE_READY || op==CARD_READY) {
        int ready=available && a && !state.cardResumePending && state.cardSceneDepth==0 && state.cardContext<2147483647;
        if (ready && !state.cardReady) ++state.cardContext;
        state.cardReady=ready;
    } else if (c && cardCommand(c->kind) && c->generation==state.generation) {
        CardResult *result=&cardResults[c->id % HISTORY];
        int bulk=bulkCardRead(c->kind);
        int itemStar=itemStarCommand(c->kind);
        if (op==(itemStar ? CLAIM_ITEM_STAR : 1) && c->state==1) {
            if (!available || !state.cardReady || c->context!=state.cardContext || GetTickCount()-c->submitted>3000) {
                c->state=3; state.lastCommandState=3; state.pendingId=0;
            } else {
                result->partStart=result->count;
                c->state=EXECUTING;
                // Reuse the script's bounded 32-row page in each game update.
                reply=bulk ? CARD_PAGE : c->kind;
            }
        } else if (itemStar && c->state==EXECUTING) {
            if (op==3) reply=c->argument2;
            else if (op==COMPLETE_ITEM_STAR) {
                int valid=a>=0 && (b==a || (a<=2147483647/2 && b==a*2)) &&
                    (c->kind!=CARD_SET_ITEM_STAR || a==c->argument2);
                result->star=a; result->effectiveItemStar=b;
                c->state=valid && available && state.cardReady && c->context==state.cardContext ? 2 : 3;
                state.lastCommandState=c->state; state.pendingId=0;
            }
        } else if (c->state==EXECUTING) {
            CardRow *row=result->count && c->kind!=CARD_OWNERSHIP ? &result->rows[result->count-1] : NULL;
            if (op==2) reply=c->argument+result->partStart;
            else if (op==3) reply=c->argument2;
            else if (op==4) {
                if (result->count>=cardLimit(c->kind) || a<0 || a>=CARD_ROW_LIMIT || b<0 || b>7 ||
                    (bulk && (a!=c->argument+result->count || result->count-result->partStart>=CARD_PAGE_SIZE))) result->invalid=1;
                else if (c->kind==CARD_OWNERSHIP) result->owned[result->count++]=(unsigned char)(b&1);
                else {
                    row=&result->rows[result->count++]; row->index=a; row->flags=b;
                    row->idLength=row->characterLength=0;
                }
            } else if (op==5 && row) cardText(result,row->id,&row->idLength,a);
            else if (op==6 && row) cardText(result,row->character,&row->characterLength,a);
            else if (op==7 && row && result->count==1 && row->idLength && !result->invalid &&
                     available && state.cardReady && c->context==state.cardContext) {
                char actual[CARD_KEY_SIZE];
                char *p=hexBytes(actual,row->id,row->idLength); *p++='.';
                p=hexBytes(p,row->character,row->characterLength); *p=0;
                reply=equal(actual,result->expected);
            } else if (op==8 && row) row->flags|=1;
            else if (op==9) { result->star=a; result->exp=b; }
            else if (op==10) { result->nextExp=a; result->maxStar=b; }
            else if (op==11) {
                if (bulk) {
                    LONG start=c->argument+result->partStart;
                    if (b<=start || b>CARD_ROW_LIMIT || (result->total && result->total!=b)) result->invalid=1;
                    else {
                        LONG remaining=b-start;
                        LONG expected=remaining<CARD_PAGE_SIZE ? remaining : CARD_PAGE_SIZE;
                        if (result->count-result->partStart!=expected) result->invalid=1;
                    }
                }
                result->total=b;
                if (a && !result->invalid && available && state.cardReady && c->context==state.cardContext) {
                    if (bulk && result->count<cardLimit(c->kind) && c->argument+result->count<b) c->state=1;
                    else c->state=2;
                } else c->state=3;
                if (c->state!=1) { state.lastCommandState=c->state; state.pendingId=0; }
            }
        }
    }
    LeaveCriticalSection(&gate); return reply;
}
