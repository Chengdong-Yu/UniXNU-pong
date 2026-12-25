# Native call-state events and physical LTE measurements

Target: Pong SM8475/X65, iPhone17,2 native22G100 Darwin24 arm64e.

The305 query translation produces primary VoLTE availability1 from real IMSA registration2/voice2/enabled1, while TU's cached support/availability remain0. The next adapter therefore observes real physical IMS state changes and delivers the original native callCapabilitiesChanged:capabilities: callback on CSDCoreTelephonyClient's own queue. It is restricted to the inspected22G100 callservicesd UUID, exact delegate/API ABIs, weakly tracked live native clients and the actual subscription objects returned by CoreTelephony. Queued callbacks retain their objects and verify that the delegate still matches. Other subscriptions, provisioning/support decisions, errors and Dial results remain native.

The baseband now records matched primary NAS GetSignalInfo4f LTE TLV14 measurements as a versioned raw snapshot: actual RSSI/RSRP/RSRQ/SNR, monotonic time and generation. Invalid/sentinel values are rejected, the snapshot is removed on transport loss, and no bars are manufactured. Native signal-model mapping still requires the actual device measurements.

The full source kernel compiled and its fresh native map/closure reports27components and0unresolved targets. The IMS event library also compiled. The boot builder now rejects a missing local DarwinBoot24 loader before prelinking; this trial explicitly reuses the known current services300 loader with the new306kernel. Microphone capture remains a separate physical WCD938x/ADC/SoundWire/DSP/native-input task; no input endpoint is published merely because codec enumeration succeeded.
