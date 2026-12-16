# Lapis Wi-Fi join (iOS 27) — working notes, 2026-12-06

Status 2026-12-06: **iOS 27 joins the user's WPA2-PSK network and the internet works (k69, user-confirmed: the
clock set itself)**. 5 GHz channel 40, 802.11n at 20 MHz, host 4-way handshake, keys in; ~22k frames in and ~10.6k
out in about two minutes, and wifid's own re-join a minute in went through as well. Log:
device/captures/lapis_ios27_wifi_k69_joined_2026-12-06.txt.

How it got there (k65-k69):
- wifid asks DEAUTH (29) before joining; answered {version 1}, after which it sends ASSOCIATE (20).
- Darwin 27's ASSOCIATE is 656 bytes: 16.5's layout with mode/auth_lower/auth_upper as 32-bit words, so all after
  is 4 bytes later (ssid_length 0x10, name 0x14, BSSID 0x34, key 0x3c: version, length 32, kind 6 = the PMK). wifid
  sends the PMK, not the passphrase.
- k67/k68 panicked at once: XNU's fortified memcpy checks the destination *member* (object size type 1); copying
  124 bytes to `&asked->ssid_length` was ml_fatal_trap 0xbffe. Copy through `(uint8_t *)base + offsetof`.
- The sweetlog flushes every 2 s, so an instant panic leaves nothing: `lapis_log_flush_now()` (ufs.c) and LW_SAY in
  the join flush at each step.
- RSSI: frames carry RX groups 1-3 only (0x7); RCPI0/1 is read from group 3's second word (P-RXV), not group 5.

Open: tapping a network is slow before the password sheet shows; 80 MHz/VHT/HE not used (HT20 only); PMF-required
networks refused; power saving off (CAM).

## What gen4m does (MT6878 = CONNAC2X, legacy CMD IDs, not unified)

- `CFG_TX_MGMT_BY_DATA_Q = 0` on CONNAC2X: auth/assoc management frames go through the **command ring (TX15)**,
  the same ring as our commands: `nicTxCmd` with eCmdType COMMAND_TYPE_MANAGEMENT_FRAME, TXD (msdu
  aucTxDescBuffer, short/long format) followed by the 802.11 frame, one DMA segment (`halWpdmaWriteCmd`).
- Data frames (EAPOL, IP) go through the data rings in cut-through mode: the DMA descriptor covers only
  TXD + TXP (`NIC_TX_DESC_AND_PADDING_LENGTH + txd_append_size`); TXP points at the payload buffer.
- Join order (AIS/SAA): CH_PRIVILEGE 0x1c (wait for the grant event) → UPDATE_STA_RECORD 0x13 (state 1) →
  SET_BSS_INFO 0x12 → auth frame → assoc req → STA_REC state 3 → INDICATE_PM_BSS_CONNECTED 0x16 →
  4-way EAPOL on data path → ADD_REMOVE_KEY 0x07 (pairwise, group) → link up.
- Structs (gen4m include/wsys_cmd_handler_fw.h, nic_cmd_event.h): CMD_SET_BSS_INFO, CMD_UPDATE_STA_RECORD
  (size depends on 11ax/11be config: take the stock size from the trace), CMD_CH_PRIVILEGE, EVENT_CH_PRIVILEGE,
  CMD_BSS_ACTIVATE_CTRL, CMD_802_11_KEY, CMD_INDICATE_PM_BSS_CONNECTED.

## Stock module offsets (wlan_drv_gen4m_6878.ko sha 3332b5b3…)

- CMD_INFO: eCmdType +0x10, pucInfoBuffer +0x18, prMsduInfo +0x20, ucCID +0x49, ucCmdSeqNum +0x4c,
  u4TxdLen +0x6c, u4TxpLen +0x70, pucTxd +0x78, pucTxp +0x80 (from the struct; +0x6c/+0x78 confirmed by the
  existing trace scripts).
- halWpdmaWriteMsdu(x0 glue, x1 MSDU_INFO): MSDU_INFO->prPacket (skb) +0x18, u2FrameLength +0x5c,
  ucWmmQueSet +0x6a; skb->data +0xe0, skb->len +0x70 (from the disassembly).
- Probeable: cnmChMngrRequestPrivilege, cnmChMngrHandleChEvent, authSendAuthFrame, assocSendReAssocReqFrame,
  saaFsmRunEventRxAuth/RxAssoc, cnmStaRecChangeState, nicUpdateBss, nicPmIndicateBssConnected,
  nicTxProcessTxDoneEvent, wlanoidSetAddKey, halTxRingDataSelect, halWpdmaWriteMsdu, nicRxProcessDataPacket.

## Next

1. Android kprobe trace (model: artifacts/.xnu27-wifi-stock-order.NgM7gG/trace.sh) while stock reconnects to the
   saved network: every TX15 write (cid/ext/seq/TxdLen/TxpLen/eCmdType), TXD dwords of mgmt frames plus frame
   control and auth alg/seq/status, payload dwords only for an allow-list with address/SSID/key bytes zeroed in
   awk (0x07 key material never fetched), data-ring writes (ring, length). Needs the user present and their OK.
2. Implement in lapis_wifi.c: mgmt TX on TX15, CH_PRIVILEGE/STA_REC/BSS_INFO, host 4-way handshake, data TX ring
   + RX data → hakios_net_input, link state.
