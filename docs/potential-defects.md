# Potential defects — production contract audit

Read-only audit of runtime source at `2a46b04a7c15337f17d386c74ffd884c6dd75f91`, 2026-12-17. This is an investigation ledger, not the roadmap or implementation authorization. Preserve accepted behavior; confirm actual production reachability and provider semantics before proposing corrections. No runtime changes or compiled tests performed. Contracts: [AGENTS](../AGENTS.md), [freshness](freshness.md), [storage](storage.md).

## F1 — Qualified empty storage extent

**Status:** candidate; provider evidence required. **Priority:** high.

- `src/LiveStoragePolicy.h`, QualifyReply rejects rows.empty(); Qualify sets extentKnown=false when expected is zero.
- Production caller: `src/NativeAccounts.cpp:987–994`, QualifyBoundReply and subsequent Capture; empty reply is reported NoFacts when qualification fails. Capture receipt with no fields also returns false.
- Contract: independently established empty extent is authoritative, not missing evidence. Do not infer empty extent from an unqualified zero-row response.
- Verify actual provider zero-position representations and ABI status contract, host capture/receipt persistence, and older positive membership retirement. Do not remove geometry validation or assume every empty reply is complete.

## F2 — Wallet fallback and current receipt expiry

**Status:** production caller traced; policy applicability still to verify. **Priority:** high.

- `src/LiveWalletPolicy.h`, DisplayRow and SelectBalance prefer independently stamped API fallback when liveCurrent is false.
- `src/NativeAccounts.cpp:2834–2854`, CurrentLiveWalletStamp requires current gameplay and unexpired CurrentStamp; IsWalletFresh compares that stamp to row.observedUs; balance selection passes IsWalletFresh into SelectBalance.
- This establishes a production path from receipt expiry to API fallback or unknown balance, even if a retained Live observation exists. Verify wallet-specific D15.2 scope and whether the consumer requires current-action evidence versus retained browsing; do not equate those contracts.
- Trace Wallet UI, Shopping affordability, API demand and disable-Live behavior; test expiry, zoning, account switch, zero balances and both source arrival orders.

## F3 — Optional binding failure isolation

**Status:** candidate; ABI validation and reachability required. **Priority:** investigate.

- `src/LiveStoragePolicy.h`, QualifyBoundReply rejects entire reply on invalid row, unadvertised binding, or failed DecodeBinding. Production caller is NativeAccounts.cpp:987–994.
- Contract: malformed structural/identity evidence may be rejected; independently unusable optional fields must not invalidate qualified position or quantity.
- Trace provider wire validator, DecodeBinding, extension negotiation and actual malformed/unknown cases. Distinguish impossible wire contract from legitimate omitted optional binding. Preserve actual structural safeguards; no blanket relaxation.

## Audit continuation

Next: wallet UI and dispatch callers, provider storage extent and binding contracts, combined/narrow API remainder, session retention, dependent installed stock, full manual sync and disable-Live paths. Record evidence and disposition even when a candidate is disproved.
