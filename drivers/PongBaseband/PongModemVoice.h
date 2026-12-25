/* SPDX-License-Identifier: BSD-2-Clause-Patent
 * Independent physical VOICE state owner. Public QMI VOICE0003/002f/002e
 * schemas; no Dial, Answer, EndCall, number, credentials or SIM writes.
 * This observes the discovered endpoint, without assuming a SIM binding.
 */
constexpr uint32_t ModemVoicePort=0x154;
struct PongModemVoice {
    struct Query {
        uint16_t message,transaction=0;
        bool pending=false,done=false;
        uint64_t deadline=0,refresh=0,generation=0;
    } queries[2]={{3},{0x2f}};
    PongQrtrServer endpoint{};
    bool present=false,subscribed=false,noted=false,errorNoted=false;
    uint16_t transaction=0;
    void offline() {
        pong_baseband_transport_voice_unavailable(ModemVoicePort,endpoint.node,endpoint.port);
        present=subscribed=false;
        for(auto &q:queries){const auto message=q.message;q={};q.message=message;}
    }
    void server(const PongQrtrServer *s,bool added) {
        if(s->service!=9)return;
        if(added&&(!present||(s->instance>>8)<(endpoint.instance>>8))) {
            offline();endpoint=*s;present=true;
        }else if(!added&&present&&s->node==endpoint.node&&s->port==endpoint.port)offline();
    }
    void poll() {
        if(!present||!pong_modem_is_ready())return;
        const uint64_t now=nowMs();
        for(auto &q:queries) {
            if(q.pending&&now<q.deadline)continue;
            if(q.pending) {
                q.pending=false;q.done=true;q.refresh=now+30000;
                if(q.message==0x2f)pong_baseband_transport_voice_unavailable(ModemVoicePort,endpoint.node,endpoint.port);
            }
            if(q.done&&(!q.refresh||now<q.refresh))continue;
            uint8_t data[16]={};unsigned bytes=7;
            uint16_t next=uint16_t(transaction+1);if(!next)next=1;
            cbd_wr16(data+1,next);cbd_wr16(data+3,q.message);
            if(q.message==3){const uint8_t one=1;bytes+=cbd_tlv(data+bytes,sizeof data-bytes,0x13,&one,1);}
            cbd_wr16(data+5,uint16_t(bytes-7));
            PongVoiceState before{};(void)pong_baseband_copy_voice_state(&before);
            if(!pong_modem_qrtr_send(&control.qrtr,ModemVoicePort,endpoint.node,endpoint.port,data,bytes)) {
                transaction=next;q.transaction=next;q.pending=true;q.done=false;
                q.deadline=now+5000;q.generation=before.generation;
            }
        }
    }
    bool receive(uint32_t node,uint32_t port,const uint8_t *sdu,unsigned bytes) {
        if(!present||node!=endpoint.node||port!=endpoint.port||!cbd_sdu_ok(sdu,bytes))return true;
        const unsigned message=cbd_rd16(sdu+3);
        if(sdu[0]==4&&message==0x2e) {
            (void)pong_baseband_transport_voice_message(ModemVoicePort,node,port,sdu,bytes,false);return true;
        }
        if(sdu[0]!=2)return true;
        for(auto &q:queries)if(q.pending&&q.message==message&&q.transaction==cbd_rd16(sdu+1)) {
            q.pending=false;q.done=true;const unsigned error=cbd_error(sdu,bytes);
            q.refresh=error?nowMs()+30000:q.message==3?0:nowMs()+5000;
            if(error) {
                if(!errorNoted){errorNoted=true;IOLog("Pong voice owner: physical message=%x error=%u; unavailable state retained\n",message,error);}
                if(q.message==0x2f)pong_baseband_transport_voice_unavailable(ModemVoicePort,node,port);
                return true;
            }
            if(q.message==3){subscribed=true;return true;}
            PongVoiceState current{};(void)pong_baseband_copy_voice_state(&current);
            // An indication received after this query was sent is newer
            // authority. Do not overwrite it with an older query snapshot.
            if(current.generation!=q.generation){q.refresh=nowMs()+200;return true;}
            const bool applied=pong_baseband_transport_voice_message(ModemVoicePort,node,port,sdu,bytes,true);
            if(applied&&!noted) {
                noted=true;IOLog("Pong voice owner: physical call-list query accepted; native call/audio integration remains separately required\n");
            }
            return true;
        }
        return true;
    }
} modemVoice;
