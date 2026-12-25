/* SPDX-License-Identifier: GPL-2.0-only */
/* System packet structure follows UniXNU-sheng QcomIris/IrisSystem.c.
 * UBWC values and command/property IDs were independently checked against
 * Nothing's waipio_data/hfi_packet_sys_init at c402fcdb3a1523d10b15ef1123bced45456f7592.
 * Firmware, power, SID and physical addresses remain board-owned inputs.
 */
#include "PongIrisPlatform.h"
#include "QcomIrisHfi.h"
enum {
    PongInit=0x01000001, PongUbwcChannels=0x03000003,
    PongUbwcMal=0x03000004,PongUbwcHbb=0x03000005,
    PongUbwcSwizzle1=0x03000006,PongUbwcSwizzle2=0x03000007,
    PongUbwcSwizzle3=0x03000008,PongUbwcSpreading=0x03000009
};
uint32_t pong_iris_system_init(uint8_t *buffer,uint32_t capacity,uint32_t *header_id,uint32_t *packet_id) {
    /* Eight packets, each32 bytes plus its4-byte payload, and a32-byte
     * header. Refuse insufficient storage before changing sequence IDs. */
    if(!buffer||!header_id||!packet_id||capacity<32+8*36)return 0;
    uint32_t next_header=*header_id,next_packet=*packet_id;
    struct qcom_iris_hfi_writer writer;
    qcom_iris_hfi_begin(&writer,buffer,capacity,0,next_header++);
    const uint32_t architecture=1; /* HFI_VIDEO_ARCH_LX */
    qcom_iris_hfi_add(&writer,PongInit,HFI_HOST_FLAGS_RESPONSE_REQUIRED|
        HFI_HOST_FLAGS_INTR_REQUIRED|HFI_HOST_FLAGS_NON_DISCARDABLE,
        HFI_PAYLOAD_U32,HFI_PORT_NONE,next_packet++,&architecture,sizeof architecture);
    const struct {uint32_t property,value;} config[]={
        {PongUbwcChannels,8},{PongUbwcMal,32},{PongUbwcHbb,16},
        {PongUbwcSwizzle1,0},{PongUbwcSwizzle2,1},{PongUbwcSwizzle3,1},{PongUbwcSpreading,1}
    };
    for(unsigned i=0;i<sizeof config/sizeof config[0];i++)
        qcom_iris_hfi_add(&writer,config[i].property,HFI_HOST_FLAGS_NONE,
            HFI_PAYLOAD_U32,HFI_PORT_NONE,next_packet++,&config[i].value,4);
    const uint32_t size=qcom_iris_hfi_size(&writer);
    if(size){*header_id=next_header;*packet_id=next_packet;}
    return size;
}
bool pong_iris_iova_range(bool pixel,uint64_t address,uint64_t bytes) {
    const uint64_t start=pixel?PONG_IRIS_PIXEL_IOVA_BASE:PONG_IRIS_NS_IOVA_BASE;
    const uint64_t span=pixel?PONG_IRIS_PIXEL_IOVA_BYTES:PONG_IRIS_NS_IOVA_BYTES;
    return bytes&&!(address&4095)&&!(bytes&4095)&&address>=start&&
        address-start<span&&bytes<=span-(address-start);
}
