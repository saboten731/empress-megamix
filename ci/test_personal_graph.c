/* Synthetic memory card. No game executable, chart or user save required. */
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
typedef unsigned char u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef int32_t s32;
#include "songdb.h"
#include "song_resources.h"
#define LOOP_PAD() ((void)0)
#define memcpy_ memcpy
#define malloc_ malloc
#define free_ free
#define ps_native_record(a,b,c) ((u8 *)0)
#define ps_score_object() ((u8 *)0)
#define rec_of(a,b) ((u8 *)0)
#define PLAY_PREVIEW_ACTIVE() preview
static int preview;
static sdb_t sdb;
static void window_reset(void){}
#include "runtime.inc"

#define LIMIT (1024*1024)
static u8 card[2][LIMIT], native[CP_NATIVE_BYTES], loaded[CP_NATIVE_BYTES];
static u32 bytes[2],pos,available=2*LIMIT;
static int result,fail_write,active;
static const char *paths[]={"A","B"};
static mp_work work;

static int start(void *ctx,int op,const char *path,int fd,void *p,u32 n,mp_u64 arg)
{
    (void)ctx;(void)fd;result=0;
    if(path)active=path[0]-'A';
    assert(active>=0 && active<2);
    switch(op){
    case MP_TSTAT: *(mp_file_stat *)p=(mp_file_stat){bytes[active],bytes[active]!=0,0};break;
    case MP_TSPACE: *(mp_file_space *)p=(mp_file_space){available,1024,1};break;
    case MP_TOPEN: pos=0;result=1;break;
    case MP_TCLOSE: break;
    case MP_TSEEK: assert(arg<=LIMIT);result=pos=(u32)arg;break;
    case MP_TREAD:
        assert(pos+n<=bytes[active]);memcpy(p,card[active]+pos,n);pos+=n;result=n;break;
    case MP_TWRITE:
        assert(pos+n<=LIMIT);
        if(fail_write && !--fail_write){result=-1;break;}
        memcpy(card[active]+pos,p,n);pos+=n;result=n;
        if(pos>bytes[active])bytes[active]=pos;
        break;
    default:assert(0);
    }
    return 0;
}
static int poll(void *ctx,int *out){(void)ctx;*out=result;return 1;}

static int transact(int flags)
{
    mp_storage storage={0,start,poll,LIMIT,1};
    pc_job_t j={0};
    mp_source source={&j,pc_source_describe,pc_source_read};
    mp_visitor visitor={&j,pc_load_section,pc_load_page};
    j.native=flags?native:loaded;j.input.uuid[0]=1;j.input.sections=3;
    if(flags){
        assert(ps_collect(&j.records,&j.count));
        j.domains=pc_domains;
        for(pc_domain *d=j.domains;d;d=d->next)
            if(d->section.type!=MP_METADATA)j.input.sections++;
    }else j.tail=&j.domains;
    u8 *raw=malloc(mp_tx_bytes()+63);
    mp_transaction *t=(void *)(((uintptr_t)raw+63)&~(uintptr_t)63);
    int r=mp_tx_begin(t,&storage,paths,j.input.uuid,flags,
                      flags?&j.input:0,flags?&source:0,flags?0:&visitor,&work);
    assert(!r);
    for(int i=0;!mp_tx_step(t);i++)assert(i<100000);
    r=mp_tx_error(t);
    if(!flags){
        if(!r)r=pg_validate(j.domains);
        if(!r){
            assert(j.native_seen && j.charts_seen && !memcmp(native,loaded,sizeof native));
            pc_forget();pc_domains=j.domains;ps_apply_imports(j.records,j.count);
        }else pc_domains_free(j.domains);
    }
    free(j.records);free(raw);return r;
}

static void bind_song(int song,int slot)
{
    sdb.slot_of[song]=slot;sdb.alias_of[slot]=song;
    memcpy(save_of(song,0,0),slot_saved+slot*0x230,0x230);
}
static void earned(int song,int score)
{
    u8 *sv=save_of(song,1,1);
    sv[8]=score;sv[9]=score>>8;sv[11]=0x30;sv[15]=0xa0;
    ps_share_record(song,1,1);
}
/* A total is sufficient to leave FIRST TRY, but never a live sample.
 * Start with a dirty buffer, just as on a retry without a usable graph. */
static void missing_curve(void *owner,int song,int best)
{
    short score=123;
    u16 curve[61];
    memset(curve,0x55,sizeof curve);
    assert(personal_best(owner,song,0,1)==best);
    assert(!personal_read(owner,song,0,1,curve,&score));
    assert(score==-1 && curve[0]==0 && curve[60]==0x5555);
}

int main(void)
{
    static u8 ids[4][16]={{3},{2},{1},{4}},alias[3],records[3*0x134],saves[NSAVE*0x230];
    static u16 index[(FIRST+3)*10];
    u8 run[60]={0},*owner=native;
    short score=0;u16 curve[61]={0};
    memset(index,255,sizeof index);memset(sdb.slot_of,255,sizeof sdb.slot_of);
    sdb.n_new=3;sdb.identity_version=1;sdb.identity_count=4;
    sdb.chart_index=index;sdb.chart_ids=ids[0];sdb.alias_of=alias;sdb.recs=records;sdb.saves=saves;
    index[FIRST*10+1]=0;index[FIRST*10+6]=1;index[FIRST*10+2]=2;
    index[(FIRST+1)*10+1]=3;index[(FIRST+2)*10+2]=0;
    assert(ensure_saves());save_profile_config[1]=2;
    native[100]=0x5a;cp_write32(native,cp_crc_full(native+4,sizeof native-4));
    bind_song(128,0);bind_song(104,1);bind_song(105,2);
    /* Rate: the label must accept only a matching bound record. */
    for(int mode=0;mode<6;mode++){
        u8 *sv=save_of(128,mode==5?0:mode,1);
        assert(!resource_rate_available(-128,1,mode,sv));
        records[0x10a]=200;records[0x116]=80;records[0x118]=90;
        assert(resource_rate_available(-128,1,mode,sv)==(mode!=4));
        assert(!resource_rate_available(-1,1,mode,sv));
        assert(!resource_rate_available(-128,1,mode,save_of(104,0,1)));
        records[0x10a]=records[0x116]=records[0x118]=0;
    }
    /* Graph: the unplayed sentinel differs from a measured zero. */
    assert(personal_best(owner,-128,0,1)==-1);
    assert(!personal_read(owner,-128,0,1,curve,&score) && score==-1);
    missing_curve(owner,-128,-1);
    earned(128,1087);
    for(int i=0;i<2;i++){
        memset(run,17,60);run[0]=44;
        personal_write(owner,-128,0,1,run,1047);
        missing_curve(owner,-128,1087);
        assert(!*pg_link() && save_of(128,1,1)[15]==0xa0);
    }
    puts("missing personal sample after two lower scores OK");
    earned(128,1200);
    /* Old compact file with no graph, including a distinct lamp and grade. */
    assert(!transact(MP_TX_SAVE|MP_TX_CREATE));assert(!transact(0));
    assert(personal_best(owner,-128,0,1)==1200);
    assert(!personal_read(owner,128,0,1,curve,&score));
    memset(run,19,60);personal_write(owner,128,0,1,run,1140);
    assert(!personal_read(owner,128,0,1,curve,&score));
    memset(run,20,60);run[0]=7;run[1]=33;curve[60]=0xbeef;
    personal_write(owner,-128,0,1,run,1200);
    assert(personal_read(owner,128,0,1,curve,&score) && score==1200);
    assert(curve[0]==7 && curve[1]==40 && curve[59]==1200 && curve[60]==0xbeef);
    assert(personal_best(owner,105,0,2)==1200);
    assert(personal_best(owner,128,0,2)==-1 && personal_best(owner,128,1,1)==-1);
    assert(personal_best(owner,104,0,1)==-1);
    for(int i=-130;i<=256;i++)if(i!=-128 && i!=128 && i!=105 && i!=104){
        personal_write(owner,i,0,1,run,1200);assert(personal_best(owner,i,0,1)==-1);
    }
    preview=1;personal_write(owner,104,0,1,run,1200);preview=0;
    assert(personal_best(owner,104,0,1)==-1);
    assert(personal_best(0,128,0,1)==-1 && personal_best(owner,128,2,1)==-1);
    assert(personal_best(owner,128,0,3)==-1 && personal_best(owner,128,0,5)==-1);
    assert(stash_alias(128));assert(stash_alias(104));
    sdb.slot_of[104]=NOSLOT;bind_song(128,1);bind_song(254,0);
    assert(personal_best(owner,-128,0,1)==-1 && personal_best(owner,-2,0,1)==1200);
    memset(run,0,60);personal_write(owner,-2,1,1,run,0);
    assert(personal_best(owner,254,1,1)==0);
    assert(personal_read(owner,254,1,1,curve,&score) && !score && !curve[59]);
    personal_write(owner,254,0,1,run,0);
    assert(personal_best(owner,254,0,1)==1200);
    assert(!transact(MP_TX_SAVE));pc_forget();earned(254,0);
    assert(!transact(0));assert(personal_read(owner,-2,0,1,curve,&score) && score==1200);
    assert(pg_earned(254,0,1)==1200 && save_of(254,1,1)[15]==0xa0);
    assert(save_of(254,0,1)[11]==0x30 && curve[0]==7 && curve[59]==1200);
    memset(run,21,60);personal_write(owner,-2,0,1,run,1260);earned(254,1260);
    available=0;assert(transact(MP_TX_SAVE)==MP_SPACE);available=2*LIMIT;
    fail_write=3;assert(transact(MP_TX_SAVE)==MP_IO);
    assert(!transact(0) && personal_best(owner,-2,0,1)==1200);
    personal_write(owner,-2,0,1,run,1260);earned(254,1260);
    assert(!transact(MP_TX_SAVE));assert(!transact(0));
    assert(personal_read(owner,-2,0,1,curve,&score) && score==1260);
    memset(run,21,60);run[0]--;run[1]++;
    personal_write(owner,254,0,1,run,1260);
    assert(!transact(MP_TX_SAVE|MP_TX_SKIP_SAME));assert(!transact(0));
    assert(personal_read(owner,254,0,1,curve,&score) && curve[0]==20);
    /* A score raised by an older writer must suppress an obsolete curve. */
    earned(254,1300);
    assert(personal_best(owner,254,0,1)==1300);
    assert(!personal_read(owner,254,0,1,curve,&score) && score==-1);
    assert(!transact(MP_TX_SAVE));pc_forget();assert(!transact(0));
    missing_curve(owner,-2,1300);
    earned(254,1260);
    pc_domain *domain=*pg_link();
    /* Simulate a full opaque budget without allocating half a MiB. */
    pc_domain opaque={0};
    opaque.section.type=MP_COURSES;opaque.section.bytes=PC_OPAQUE_BUDGET-256;
    domain->next=&opaque;
    personal_write(owner,128,0,1,run,1260);
    assert(personal_best(owner,128,0,1)==-1 && domain->section.count==2);
    domain->next=0;
    domain->data[20]^=1;assert(pg_validate(pc_domains)==MP_CORRUPT);domain->data[20]^=1;
    domain->section.version++;
    assert(personal_section(&domain->section)==0 && transact(MP_TX_SAVE)==MP_CONFLICT);
    domain->section.version--;
    personal_reset(owner,254,1,1);assert(personal_best(owner,254,1,1)==-1);
    assert(!transact(MP_TX_SAVE));assert(!transact(0));
    assert(personal_best(owner,254,1,1)==-1 && personal_best(owner,254,0,1)==1260);
    /* A newer mandatory envelope must never look like a fresh card. */
    card[0][8]++;cp_write32(card[0]+124,cp_crc_full(card[0],124));
    assert(transact(0)==MP_UNSUPPORTED && transact(MP_TX_SAVE)==MP_UNSUPPORTED);
    assert(personal_best(owner,254,0,1)==1260);
    pc_forget();free(slot_saved);
    puts("personal graph, alias, compact migration, A/B recovery and guards OK");
}
