# Lapis Wi-Fi join (iOS 27) — working notes, 2026-12-06

Status: Settings lists networks (k64). `lw_join` in device/xnu27-patches/lapis_touch/lapis_wifi.c still returns
EOPNOTSUPP. Nothing below has been run on the phone yet.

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
