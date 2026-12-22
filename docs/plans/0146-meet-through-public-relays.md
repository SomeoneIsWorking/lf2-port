---
id: 146
title: Players meet through public relays instead of ZeroTier
status: in-progress
created: 2026-12-22
---

Decided 2026-12-22: public relays are preferred over ZeroTier for online play, and nobody may be
harmed by playing online.

## Design

- One code. The host's invite goes to the friend by chat; the friend's reply travels to the host through
  public Nostr relays (`lucent::p2p::Rendezvous`), sealed and signed with keys only that invite gives. If no
  relay takes it within 12 s, the friend is shown the reply code to send by hand.
- The match itself never goes through a relay: the two games connect to each other, encrypted.
- LF2 no longer links or starts ZeroTier.
- The invite works for one friend, for ten minutes, and no log or bug report holds it.
- What a relay or a stranger can do, and what a relay still sees, is in Lucent's `docs/p2p.md`, "Rendezvous".

## What the player is told

Playing directly shows each player the other's internet address. The menu says so where a code is copied
and where one is pasted. ZeroTier showed it too whenever it found a direct path.

## Progress

- 2026-12-22: built and shown in a lab with the host behind a firewall
  (`tools/routes/online_meeting_test.py --walled`), and four of the five default public relays carry a reply.

## Open

- A meeting between two real networks.
- Two players whose routers both give every destination another port cannot connect. ZeroTier's roots relayed
  for such a pair. Lifting it needs a relay that carries whole matches.
