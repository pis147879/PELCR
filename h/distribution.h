
/* Header for the Manager for distribution of workload

 Copyright (C) 1997-2015 Marco Pedicini

 This file is part of PELCR.

 PELCR is free software: you can redistribute it and/or modify
 it under the terms of the GNU General Public License as published by
 the Free Software Foundation, either version 3 of the License, or
 (at your option) any later version.

 PELCR is distributed in the hope that it will be useful,
 but WITHOUT ANY WARRANTY; without even the implied warranty of
 MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 GNU General Public License for more details.

 You should have received a copy of the GNU General Public License
 along with PELCR.  If not, see <http://www.gnu.org/licenses/>.  */

#ifndef distribution_h
#define distribution_h

void InitTable(); /**/

void buf_flush(); /**/

int LightProcess7(int dest);                           /**/
struct edge;
int LightProcess9(int dest, struct edge *XI, struct edge *XJ); /* node near a source (2026-12-19) */
void PlacementStats(void); /* PELCR_PLACE=2: nodes moved by the spread phases */
void PlacementSetup(void);                                       /* PELCR_PLACE, PELCR_PLACE_RATIO */
void ResetLightProcessPolicy(void);                    /**/

void SendCreateNewNode(int dest, int sto, edge *nS); /**/
int NouvelleReservation(int dest);                   /**/
void PopMessage(struct messaggio *m, struct mbuffer *l);
void DropMessage(struct mbuffer *l);
void PushMessage(struct messaggio *m);
int HoldOn(void);     /* PELCR_HOLD=1: the last edge toward each seminode waits for its EOT (distribution.c) */
void HoldFlush(void); /* ... a process with nothing else to do sends what it keeps */
extern long hold_used, hold_kept, hold_merged, hold_idle;

void *ThreadReceiveMsgs();
void *ThreadInteraction();

#endif
