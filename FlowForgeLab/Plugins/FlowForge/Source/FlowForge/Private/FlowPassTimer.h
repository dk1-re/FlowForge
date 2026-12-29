#pragma once

#include "CoreMinimal.h"
#include "DynamicRHI.h"
#include "RHI.h"
#include "RHICommandList.h"
#include "RenderGraphBuilder.h"

// Render-thread only. Do not wait for the driver, and do not recycle an in-flight query.
// The intervals include GPU stalls, barriers and intervening work on this queue.
namespace FlowForgeTiming
{
    template<int32 N>
    class TPassTimer
    {
    public:
        struct FRecord
        {
            FRenderQueryRHIRef Query[N];
            uint32 Frame = 0;
            int32 Step = 0;
            bool bPending = false;
            int32 Tag = 0;
            FIntPoint Extent = FIntPoint::ZeroValue;
            FIntPoint Grid = FIntPoint::ZeroValue;
        };

        template<typename FOnResult>
        FRecord* Poll(bool bEnable, FOnResult OnResult)
        {
            if (!bEnable && !bActive) return nullptr;
            if (!GDynamicRHI || !GSupportsTimestampRenderQueries ||
                (GDynamicRHI->GetInterfaceType() != ERHIInterfaceType::D3D11 &&
                 GDynamicRHI->GetInterfaceType() != ERHIInterfaceType::D3D12))
                return nullptr;
            const uint32 Frame = GFrameNumberRenderThread;
            FRecord* Available = nullptr;
            bActive = false;
            for (auto& Record : Records)
            {
                if (Record.bPending && Frame - Record.Frame >= 8)
                {
                    uint64 Time[N] = {};
                    bool bComplete = true;
                    for (int32 I=N-1; I>=0; --I)
                    {
                        if (!RHIGetRenderQueryResult(Record.Query[I], Time[I], false))
                        {
                            bComplete = false;
                            break;
                        }
                    }
                    if (bComplete)
                    {
                        Record.bPending = false;
                        uint32 US[N-1] = {};
                        bool bValid = Time[0] > 0;
                        for (int32 I=1; I<N; ++I)
                        {
                            bValid &= Time[I]>=Time[I-1];
                            US[I-1] = uint32(Time[I]-Time[I-1]);
                        }
                        if (bValid) OnResult(Record, US);
                    }
                }
                bActive |= Record.bPending;
                if (!Available && !Record.bPending) Available = &Record;
            }
            if (!bEnable || !Available) return nullptr;
            for (auto& Q : Available->Query)
            {
                if (!Q.IsValid()) Q = RHICreateRenderQuery(RQT_AbsoluteTime);
                if (!Q.IsValid()) return nullptr;
            }
            Available->Frame = Frame;
            Available->bPending = bActive = true;
            return Available;
        }

        static void Stamp(FRDGBuilder& Graph, const FRecord* Record, int32 Index)
        {
            if (!Record) return;
            check(Index>=0 && Index<N);
            Graph.AddPass(RDG_EVENT_NAME("Timing.Marker[%d]", Index), ERDGPassFlags::None,
                [Q=Record->Query[Index]](FRHICommandList& Cmd) { Cmd.EndRenderQuery(Q); });
        }

    private:
        FRecord Records[32];
        bool bActive = false;
    };
}
