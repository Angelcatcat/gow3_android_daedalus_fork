// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <array>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstdint>
#include <map>
#include <string>
#include <tuple>
namespace Vulkan::Gow49 {
using Counters55 = std::array<std::uint64_t,5>;
struct Key55 {
    Work w;
    unsigned width, height, x, y, z;
    bool operator<(const Key55& b) const {
        return std::tie(w,width,height,x,y,z)<std::tie(b.w,b.width,b.height,b.x,b.y,b.z);
    }
};
struct Sum55 {
    Counters55 ctr{};
    Id calls{}, zeroTicks{}, ticks{}, noWork{}, groups{}, badGroups{}, expected{};
    // A timestamp pair covers the entire draw/dispatch, including fixed costs.
    // Never charge zero-work dispatches to the units of another call.
    Counters55 timedUnits{}, timedTicks{};
    Id groupTicks{}, timedGroups{}, unmeasuredWork{}, idleTicks{};
    void add(const Work& w, Id dt, const Counters55* q) {
        ++calls;
        ticks+=dt;
        zeroTicks+=!dt;
        if (!q) return;
        for (unsigned k=0;k<5;k++) {
            ctr[k]+=(*q)[k];
            if (dt && (*q)[k]) {
                timedUnits[k]+=(*q)[k];
                timedTicks[k]+=dt;
            }
        }
        const bool idle=w.kind<Compute ? !(*q)[2] && !(*q)[3] : !(*q)[4];
        if (idle) idleTicks+=dt;
        else if (!dt) ++unmeasuredWork;
        if (w.kind<Compute) {
            noWork+=!(*q)[2] && !(*q)[3];
            return;
        }
        const Id local=Id(w.x)*w.y*w.z;
        const Id cs=(*q)[4];
        noWork+=!cs;
        if (w.kind==Compute) expected+=Id(w.dx)*w.dy*w.dz;
        if (!local || cs%local) ++badGroups;
        else {
            groups+=cs/local;
            if (cs && dt) {timedGroups+=cs/local;groupTicks+=dt;}
        }
    }
};
struct Export55 {
    const char* dir=std::getenv("GOW2018_WORK55");
    unsigned serial{};
    std::map<Key55,Sum55> rows;
    void add(Work w, Id dt, const Counters55* c) {
        rows[{w,w.width,w.height,w.x,w.y,w.z}].add(w,dt,c);
    }
    void finish(unsigned frame, double period, bool valid, long long startUs) {
        if (!dir || !*dir) {rows.clear();return;}
        const auto path=std::string(dir)+"/work55-"+std::to_string(++serial%96)+".csv";
        const auto tmp=path+".tmp";
        auto* f=std::fopen(tmp.c_str(),"w");
        if (!f) {std::fprintf(stderr,"GOW55 work open failed\n");rows.clear();return;}
        std::fprintf(f,"frame,start_mono_us,kind,ps_or_cs,vs,targets,width,height,local_x,local_y,local_z,calls,zero_ticks,ns,stats_valid,ia_vertices,ia_primitives,vs_invocations,fs_invocations,cs_invocations,zero_work,groups,invalid_group_calls,direct_requested_groups,ns_per_vs,ns_per_fs,ns_per_cs,ns_per_group,zero_work_ns,work_without_ticks,timed_vs,timed_fs,timed_cs,timed_groups,vs_draw_ns,fs_draw_ns,cs_dispatch_ns\n");
        Counters55 total{};
        for (const auto& [key,s]:rows) {
            const auto& w=key.w;
            const char* names[]={"draw","draw_indirect","dispatch","dispatch_indirect"};
            const double ns=double(s.ticks)*period;
            std::fprintf(f,"%u,%lld,%s,%016llx,%016llx,%u,%u,%u,%u,%u,%u,%llu,%llu,%.4f,%d",
                frame,startUs,names[w.kind],(unsigned long long)w.hash,(unsigned long long)w.vs,
                w.colors,key.width,key.height,key.x,key.y,key.z,
                (unsigned long long)s.calls,(unsigned long long)s.zeroTicks,ns,int(valid));
            for (unsigned k=0;k<5;k++) {
                total[k]+=s.ctr[k];
                if (valid) std::fprintf(f,",%llu",(unsigned long long)s.ctr[k]);
                else std::fputc(',',f);
            }
            auto number=[&](bool ok,Id v){
                if (ok) std::fprintf(f,",%llu",(unsigned long long)v);
                else std::fputc(',',f);
            };
            number(valid,s.noWork);
            number(valid && w.kind>=Compute && !s.badGroups,s.groups);
            number(valid && w.kind>=Compute,s.badGroups);
            // Requested counts can differ from executed groups under predication.
            number(valid && w.kind==Compute,s.expected);
            auto ratio=[&](Id units,Id time) {
                if (valid && units && s.ticks) std::fprintf(f,",%.9f",double(time)*period/double(units));
                else std::fputc(',',f);
            };
            for (unsigned k=2;k<5;k++) ratio(s.timedUnits[k],s.timedTicks[k]);
            ratio(s.badGroups?0:s.timedGroups,s.groupTicks);
            auto duration=[&](Id ticks) {
                if (valid) std::fprintf(f,",%.4f",double(ticks)*period);
                else std::fputc(',',f);
            };
            duration(s.idleTicks);
            number(valid,s.unmeasuredWork);
            for (unsigned k=2;k<5;k++) number(valid,s.timedUnits[k]);
            number(valid && w.kind>=Compute && !s.badGroups,s.timedGroups);
            for (unsigned k=2;k<5;k++) duration(s.timedTicks[k]);
            std::fputc('\n',f);
        }
        const bool error=std::ferror(f);
        if (std::fclose(f) || error || std::rename(tmp.c_str(),path.c_str()))
            std::fprintf(stderr,"GOW55 work write failed\n");
        else std::fprintf(stderr,"GOW55 work frame=%u timeUs=%lld valid=%d rows=%zu vs=%llu fs=%llu cs=%llu\n",
            frame,startUs,int(valid),rows.size(),(unsigned long long)total[2],
            (unsigned long long)total[3],(unsigned long long)total[4]);
        rows.clear();
    }
};
}
