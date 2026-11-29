/** @file src/gui/mentat.c Mentat gui routines. */

#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include "multichar.h"
#include "types.h"
#ifdef __3DS__
#include "gui_3ds.h"
#endif
#include "../os/endian.h"
#include "../os/sleep.h"
#include "../os/strings.h"
#include "../os/error.h"

#include "mentat.h"

#include "font.h"
#include "gui.h"
#include "widget.h"
#include "../audio/driver.h"
#include "../audio/sound.h"
#include "../file.h"
#include "../gfx.h"
#include "../house.h"
#include "../input/input.h"
#include "../input/mouse.h"
#include "../load.h"
#include "../opendune.h"
#include "../scenario.h"
#include "../sprites.h"
#include "../string.h"
#include "../config.h"
#include "../table/strings.h"
#include "../table/strings_lt.h"
#include "../timer.h"
#include "../tools.h"
#include "../wsa.h"

/**
 * Information about the mentat.
 *
 * eyeX, eyeY, mouthX, mouthY, otherX, otherY, shoulderX, shoulderY
 */
static const uint8 s_mentatSpritePositions[6][8] = {
	{0x20,0x58,0x20,0x68,0x00,0x00,0x80,0x68}, /* Harkonnen mentat. */
	{0x28,0x50,0x28,0x60,0x48,0x98,0x80,0x80}, /* Atreides mentat. */
	{0x10,0x50,0x10,0x60,0x58,0x90,0x80,0x80}, /* Ordos mentat. */
	{0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00},
	{0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00},
	{0x40,0x50,0x38,0x60,0x00,0x00,0x00,0x00}, /* Intro houses (mercenaries) mentat. */
};


static uint8 *s_mentatSprites[3][5];

bool g_interrogation;      /*!< Asking a security question (changes mentat eye movement). */
static uint8 s_eyesLeft;    /*!< Left of the changing eyes. */
static uint8 s_eyesTop;     /*!< Top of the changing eyes. */
static uint8 s_eyesRight;   /*!< Right of the changing eyes. */
static uint8 s_eyesBottom;  /*!< Bottom of the changing eyes. */

uint32 g_interrogationTimer; /*!< Speaking time-out for security question. */
static uint8 s_mouthLeft;   /*!< Left of the moving mouth. */
static uint8 s_mouthTop;    /*!< Top of the moving mouth. */
static uint8 s_mouthRight;  /*!< Right of the moving mouth. */
static uint8 s_mouthBottom; /*!< Bottom of the moving mouth. */

static uint8 s_otherLeft; /*!< Left of the other object (ring of Ordos mentat, book of atreides mentat). */
static uint8 s_otherTop;  /*!< Top of the other object (ring of Ordos mentat, book of atreides mentat). */
bool g_disableOtherMovement; /*!< Disable moving of the other object. */

uint8 g_shoulderLeft; /*!< Left of the right shoulder of the house mentats (to put them in front of the display in the background). */
uint8 g_shoulderTop;  /*!< Top of the right shoulder of the house mentats (to put them in front of the display in the background). */

static bool s_selectMentatHelp = false; /*!< Selecting from the list of in-game help subjects. */
static uint8 *s_helpSubjects = NULL;

static char s_mentatFilename[13];
static uint16 s_topHelpList;
static uint16 s_selectedHelpSubject;
static uint16 s_numberHelpSubjects;

/**
 * Show the Mentat screen with a dialog (Proceed / Repeat).
 * @param houseID The house to show the mentat of.
 * @param stringID The string to show.
 * @param wsaFilename The WSA to show.
 * @param musicID The Music to play.
 */
static void GUI_Mentat_ShowDialog(uint8 houseID, uint16 stringID, const char *wsaFilename, uint16 musicID)
{
	Widget *w1, *w2;

	ReadBuffer_EnsureAllocated();

	if (g_debugSkipDialogs) {
		Debug("Skipping Mentat dialog...\n");
		return;
	}

	w1 = GUI_Widget_Allocate(1, GUI_Widget_GetShortcut(String_Get_ByIndex(STR_PROCEED)[0]), 168, 168, 379, 0);
	w2 = GUI_Widget_Allocate(2, GUI_Widget_GetShortcut(String_Get_ByIndex(STR_REPEAT)[0]), 240, 168, 381, 0);

	w1 = GUI_Widget_Link(w1, w2);

	Sound_Output_Feedback(0xFFFE);

	Driver_Voice_Play(NULL, 0xFF);

	Music_Play(musicID);

	stringID += STR_HOUSE_HARKONNENFROM_THE_DARK_WORLD_OF_GIEDI_PRIME_THE_SAVAGE_HOUSE_HARKONNEN_HAS_SPREAD_ACROSS_THE_UNIVERSE_A_CRUEL_PEOPLE_THE_HARKONNEN_ARE_RUTHLESS_TOWARDS_BOTH_FRIEND_AND_FOE_IN_THEIR_FANATICAL_PURSUIT_OF_POWER + houseID * 40;

#ifdef __3DS__
	GFX_ClearBlock(SCREEN_0);
#endif
	do {
		strncpy(g_readBuffer, String_Get_ByIndex(stringID), g_readBufferSize);
#ifndef __3DS__
		sleepIdle();
#endif
	} while (GUI_Mentat_Show(g_readBuffer, wsaFilename, w1) == 0x8002);

	free(w2);
	free(w1);

	if (musicID != 0xFFFF) Driver_Music_FadeOut();
}

#ifdef __3DS__
int g_3dsMentatTapRow = -1;   /* Row (0..10) tapped on the bottom screen, or -1. */
int g_3dsMentatMove = 0;
int g_3dsMentatScroll = 0;    /* Pending scroll request from the bottom screen (-1 up, +1 down). */

/** Fetch the 11 visible help list rows for the 3DS bottom screen. Returns the selected row. */
int GUI_Mentat_3DS_GetRows(const char *text[11], bool header[11])
{
	uint8 *h = s_helpSubjects;
	uint16 i;
	for (i = 0; i < 11; i++) {
		if (h == NULL || i + s_topHelpList >= s_numberHelpSubjects || *h == '\0') {
			text[i] = "";
			header[i] = true;
			continue;
		}
		const char *title = (const char *)h + 7;
		if (g_config.language == LANGUAGE_LITHUANIAN) {
			text[i] = (strcmp(title, "Enhanced Balance") == 0) ? "Patobulintas balansas" : Strings_LT_TranslateMentatTopic(title);
		} else {
			text[i] = title;
		}
		header[i] = (h[6] == '0');
		h = String_NextString(h);
	}
	return s_selectedHelpSubject;
}
#endif

#ifdef __3DS__
static bool GUI_Mentat_IsRowHeader(uint16 row)
{
	uint8 *h = s_helpSubjects;
	for (uint16 i = 0; i < row; i++) {
		if (h == NULL || i + s_topHelpList >= s_numberHelpSubjects || *h == '\0') return true;
		h = String_NextString(h);
	}
	if (h == NULL || row + s_topHelpList >= s_numberHelpSubjects || *h == '\0') return true;
	return (h[6] == '0');
}

static void GUI_Mentat_SnapSelectableRow(Widget *w, int dir)
{
	if (s_numberHelpSubjects == 0) return;
	int guard = 0;
	while (GUI_Mentat_IsRowHeader(s_selectedHelpSubject) && guard++ < (int)s_numberHelpSubjects + 12) {
		if (dir >= 0) {
			if (s_selectedHelpSubject < 10 && s_topHelpList + s_selectedHelpSubject + 1 < s_numberHelpSubjects) {
				GUI_Mentat_List_Click(GUI_Widget_Get_ByIndex(w, s_selectedHelpSubject + 4));
			} else if (s_topHelpList + 11 < s_numberHelpSubjects) {
				GUI_Widget_Scrollbar_ArrowDown_Click(g_widgetMentatScrollbar);
			} else {
				dir = -1;
				if (s_selectedHelpSubject > 0) {
					GUI_Mentat_List_Click(GUI_Widget_Get_ByIndex(w, s_selectedHelpSubject + 2));
				} else {
					break;
				}
			}
		} else {
			if (s_selectedHelpSubject != 0) {
				GUI_Mentat_List_Click(GUI_Widget_Get_ByIndex(w, s_selectedHelpSubject + 2));
			} else if (s_topHelpList > 0) {
				GUI_Widget_Scrollbar_ArrowUp_Click(g_widgetMentatScrollbar);
			} else {
				dir = 1;
				if (s_selectedHelpSubject < 10 && s_topHelpList + 1 < s_numberHelpSubjects) {
					GUI_Mentat_List_Click(GUI_Widget_Get_ByIndex(w, s_selectedHelpSubject + 4));
				} else {
					break;
				}
			}
		}
	}
}
#endif

static void GUI_Mentat_HelpListLoop(void)
{
	uint16 key;

#ifdef __3DS__
	s_selectMentatHelp = true;
	GUI_Mentat_SnapSelectableRow(g_widgetMentatTail, 1);
	s_selectMentatHelp = false;
#endif

	for (key = 0; key != 0x8001; sleepIdle()) {
		Widget *w = g_widgetMentatTail;

		GUI_Mentat_Animation(0);

		key = GUI_Widget_HandleEvents(w);

#ifdef __3DS__
		if (g_3dsMentatMove) {
			key = g_3dsMentatMove < 0 ? 0x60 : 0x62;
			g_3dsMentatMove = 0;
		}
		/* B button: leave the Mentat help list. */
		if (g_3dsMentatExit) {
			g_3dsMentatExit = false;
			break;
		}
		if (g_3dsMentatTapRow >= 0) {
			int row = g_3dsMentatTapRow;
			g_3dsMentatTapRow = -1;
			s_selectMentatHelp = true;
			GUI_Mentat_List_Click(GUI_Widget_Get_ByIndex(w, row + 3)); /* select */
			GUI_Mentat_List_Click(GUI_Widget_Get_ByIndex(w, row + 3)); /* open */
			s_selectMentatHelp = false;
			key = 0;
		}
		if (g_3dsMentatScroll != 0) {
			int dir = (g_3dsMentatScroll < 0) ? -1 : 1;
			int steps = abs(g_3dsMentatScroll);
			s_selectMentatHelp = true;
			for (int i = 0; i < steps; i++) {
				if (dir < 0) GUI_Widget_Scrollbar_ArrowUp_Click(g_widgetMentatScrollbar);
				else GUI_Widget_Scrollbar_ArrowDown_Click(g_widgetMentatScrollbar);
			}
			GUI_Mentat_SnapSelectableRow(w, dir);
			s_selectMentatHelp = false;
			g_3dsMentatScroll = 0;
		}
#endif

		if ((key & 0x800) != 0) key = 0;

		if (key == 0x8001) break;

		key &= 0x80FF;

		s_selectMentatHelp = true;

		switch (key) {
			case 0x0053:
			case 0x0060: /* NUMPAD 8 / ARROW UP */
			case 0x0453:
			case 0x0460:
				if (s_selectedHelpSubject != 0) {
					GUI_Mentat_List_Click(GUI_Widget_Get_ByIndex(w, s_selectedHelpSubject + 2));
				} else {
					GUI_Widget_Scrollbar_ArrowUp_Click(g_widgetMentatScrollbar);
				}
#ifdef __3DS__
				GUI_Mentat_SnapSelectableRow(w, -1);
#endif
				break;

			case 0x0054:
			case 0x0062: /* NUMPAD 2 / ARROW DOWN */
			case 0x0454:
			case 0x0462:
				if (s_selectedHelpSubject < 10) {
					GUI_Mentat_List_Click(GUI_Widget_Get_ByIndex(w, s_selectedHelpSubject + 4));
				} else {
					GUI_Widget_Scrollbar_ArrowDown_Click(g_widgetMentatScrollbar);
				}
#ifdef __3DS__
				GUI_Mentat_SnapSelectableRow(w, 1);
#endif
				break;

			case 0x0055:
			case 0x0065: /* NUMPAD 9 / PAGE UP */
			case 0x0455:
			case 0x0465: {
				uint8 i;
				for (i = 0; i < 11; i++) GUI_Widget_Scrollbar_ArrowUp_Click(g_widgetMentatScrollbar);
#ifdef __3DS__
				GUI_Mentat_SnapSelectableRow(w, -1);
#endif
			} break;

			case 0x0056:
			case 0x0067: /* NUMPAD 3 / PAGE DOWN */
			case 0x0456:
			case 0x0467: {
				uint8 i;
				for (i = 0; i < 11; i++) GUI_Widget_Scrollbar_ArrowDown_Click(g_widgetMentatScrollbar);
#ifdef __3DS__
				GUI_Mentat_SnapSelectableRow(w, 1);
#endif
			} break;

			case 0x0041: /* MOUSE LEFT BUTTON */
				break;

			case 0x002B: /* NUMPAD 5 / RETURN */
			case 0x003D: /* SPACE */
			case 0x042B:
			case 0x043D:
				GUI_Mentat_List_Click(GUI_Widget_Get_ByIndex(w, s_selectedHelpSubject + 3));
				break;

			default: break;
		}

		s_selectMentatHelp = false;
	}
}

static void GUI_Mentat_LoadHelpSubjects(bool init)
{
	static uint8 *helpDataList = NULL;

	uint8 fileID;
	uint32 length;
	uint32 counter;
	uint8 *helpSubjects;
	uint16 i;

	if (init) {
		helpDataList = GFX_Screen_Get_ByIndex(SCREEN_1);

		s_topHelpList = 0;
		s_selectedHelpSubject = 0;

		sprintf(s_mentatFilename, "MENTAT%c", g_table_houseInfo[g_playerHouseID].name[0]);
		strncpy(s_mentatFilename, String_GenerateFilename(s_mentatFilename), sizeof(s_mentatFilename) - 1);
		s_mentatFilename[sizeof(s_mentatFilename) - 1] = '\0';
	}

	fileID = ChunkFile_Open(s_mentatFilename);
	length = ChunkFile_Read(fileID, HTOBE32(CC_NAME), helpDataList, GFX_Screen_GetSize_ByIndex(SCREEN_1));
	ChunkFile_Close(fileID);

#ifdef __3DS__
	/* Inject synthetic "Enhanced Balance" changelog entry at the top of the Mentat Help list */
	{
		static const char topicTitle[] = "Enhanced Balance";
		uint8 entrySize = (uint8)(7 + sizeof(topicTitle) + 1); /* header(7) + title+NUL + trailing size */
		uint32 maxBuf = GFX_Screen_GetSize_ByIndex(SCREEN_1);
		if (length + entrySize < maxBuf) {
			memmove(helpDataList + entrySize, helpDataList, length);
			helpDataList[0] = entrySize;
			helpDataList[1] = 0xFF;
			helpDataList[2] = 0xFF;
			helpDataList[3] = 0xFF;
			helpDataList[4] = 0xFF;
			helpDataList[5] = '1';
			helpDataList[6] = '1';
			memcpy(helpDataList + 7, topicTitle, sizeof(topicTitle));
			helpDataList[entrySize - 1] = 1; /* Always available from mission 1 */
			length += entrySize;
		}
	}
#endif

	s_numberHelpSubjects = 0;
	helpSubjects = helpDataList;

	counter = 0;
	while (counter < length) {
		uint8 size = *helpSubjects;

		counter += size;

		if (helpSubjects[size - 1] > g_campaignID + 1) {
			while (size-- != 0) *helpSubjects++ = '\0';
			continue;
		}

		helpSubjects[size - 1] = size;
		helpSubjects += size;
		s_numberHelpSubjects++;
	}

	helpSubjects = helpDataList;

	while (*helpSubjects == '\0') helpSubjects++;

	for (i = 0; i < s_topHelpList; i++) helpSubjects = String_NextString(helpSubjects);

	s_helpSubjects = helpSubjects;
}

static void GUI_Mentat_Draw(bool force)
{
	static uint16 displayedHelpSubject = 0;

	Screen oldScreenID;
	Widget *line;
	Widget *w = g_widgetMentatTail;
	uint8 *helpSubjects = s_helpSubjects;
	uint16 i;

	if (!force && s_topHelpList == displayedHelpSubject) return;

	displayedHelpSubject = s_topHelpList;

	oldScreenID = GFX_Screen_SetActive(SCREEN_1);

	Widget_SetAndPaintCurrentWidget(8);

	GUI_DrawSprite(SCREEN_1, g_sprites[397 + g_playerHouseID * 15], g_shoulderLeft, g_shoulderTop, 0, 0);

	GUI_DrawText_Wrapper(String_Get_ByIndex(STR_SELECT_SUBJECT), (g_curWidgetXBase << 3) + 16, g_curWidgetYBase + 2, 12, 0, 0x12);
	GUI_DrawText_Wrapper(NULL, 0, 0, 0, 0, 0x11);

	line = GUI_Widget_Get_ByIndex(w, 3);
	for (i = 0; i < 11; i++) {
		char *title = (char *)helpSubjects + 7;
		if (g_config.language == LANGUAGE_LITHUANIAN) {
			title = (strcmp(title, "Enhanced Balance") == 0) ? "Patobulintas balansas" : (char *)Strings_LT_TranslateMentatTopic(title);
		}
		line->drawParameterDown.text     = title;
		line->drawParameterSelected.text = title;
		line->drawParameterNormal.text   = title;

		if (helpSubjects[6] == '0') {
			line->offsetX          = 16;
			line->fgColourSelected = 11;
			line->fgColourDown     = 11;
			line->fgColourNormal   = 11;
			line->stringID         = 0x30;
		} else {
			uint8 colour = (i == s_selectedHelpSubject) ? 8 : 15;
			line->offsetX          = 24;
			line->fgColourSelected = colour;
			line->fgColourDown     = colour;
			line->fgColourNormal   = colour;
			line->stringID         = 0x31;
		}

		GUI_Widget_MakeNormal(line, false);
		GUI_Widget_Draw(line);

		line = GUI_Widget_GetNext(line);
		helpSubjects = String_NextString(helpSubjects);
	}

	GUI_Widget_Scrollbar_Init(GUI_Widget_Get_ByIndex(w, 15), s_numberHelpSubjects, 11, s_topHelpList);

	GUI_Widget_Draw(GUI_Widget_Get_ByIndex(w, 16));
	GUI_Widget_Draw(GUI_Widget_Get_ByIndex(w, 17));

	GUI_Mouse_Hide_Safe();
	GUI_Screen_Copy(g_curWidgetXBase, g_curWidgetYBase, g_curWidgetXBase, g_curWidgetYBase, g_curWidgetWidth, g_curWidgetHeight, SCREEN_1, SCREEN_0);
	GUI_Mouse_Show_Safe();
	GFX_Screen_SetActive(oldScreenID);
}

/**
 * Shows the Help window.
 * @param proceed Display a "Proceed" button if true, "Exit" otherwise.
 */
static void GUI_Mentat_ShowHelpList(bool proceed)
{
	Screen oldScreenID;

	oldScreenID = GFX_Screen_SetActive(SCREEN_1);

	/* ENHANCEMENT -- After visiting Mentat (the help) window, auto-repeat of keys gets disabled. */
	if (!g_dune2_enhanced) Input_Flags_SetBits(INPUT_FLAG_KEY_REPEAT);
	Input_History_Clear();

	GUI_Mentat_Display(NULL, g_playerHouseID);

	g_widgetMentatFirst = GUI_Widget_Allocate(1, GUI_Widget_GetShortcut(*String_Get_ByIndex(STR_EXIT)), 200, 168, proceed ? 379 : 377, 5);
	g_widgetMentatFirst->shortcut2 = 'n';

	GUI_Mentat_Create_HelpScreen_Widgets();

	GUI_Mouse_Hide_Safe();
	GUI_Screen_Copy(0, 0, 0, 0, SCREEN_WIDTH / 8, SCREEN_HEIGHT, SCREEN_1, SCREEN_0);
	GUI_Mouse_Show_Safe();

	GUI_Mentat_LoadHelpSubjects(true);

	GUI_Mentat_Draw(true);

	GFX_Screen_SetActive(SCREEN_0);

#ifdef __3DS__
	g_3dsMentatExit = false;
	g_3dsMentatHelpActive = true;
 g_3dsMentatMove=0; g_3dsMentatTapRow=-1; g_3dsMentatScroll=0;
 Mouse_EventHandler(0,0,false,false);
#endif

	GUI_Mentat_HelpListLoop();

#ifdef __3DS__
	g_3dsMentatHelpActive = false;
	g_3dsMentatExit = false;
	GUI_3DS_SetMentatButtons(NULL);
#endif

	free(g_widgetMentatFirst); g_widgetMentatFirst = NULL;

	Load_Palette_Mercenaries();

	GUI_Widget_Free_WithScrollbar(g_widgetMentatScrollbar);
	g_widgetMentatScrollbar = NULL;

	free(g_widgetMentatScrollUp); g_widgetMentatScrollUp = NULL;
	free(g_widgetMentatScrollDown); g_widgetMentatScrollDown = NULL;

	/* ENHANCEMENT -- After visiting Mentat (the help) window, auto-repeat of keys gets disabled. */
	if (!g_dune2_enhanced) Input_Flags_ClearBits(INPUT_FLAG_KEY_REPEAT);

	GFX_Screen_SetActive(oldScreenID);
}

/**
 * Handle clicks on the Mentat widget.
 * @return True, always.
 */
bool GUI_Widget_Mentat_Click(Widget *w)
{
	VARIABLE_NOT_USED(w);

	g_cursorSpriteID = 0;

	Sprites_SetMouseSprite(0, 0, g_sprites[0]);

	Sound_Output_Feedback(0xFFFE);

	Driver_Voice_Play(NULL, 0xFF);

	Music_Play(g_table_houseInfo[g_playerHouseID].musicBriefing);

	Sprites_UnloadTiles();

#ifdef __3DS__
	uint16 oldSelectionType = g_selectionType;
	GFX_ClearBlock(SCREEN_0);
	g_selectionType = SELECTIONTYPE_MENTAT;
#endif

	Timer_SetTimer(TIMER_GAME, false);

	GUI_Mentat_ShowHelpList(false);

	Timer_SetTimer(TIMER_GAME, true);

	Driver_Sound_Play(1, 0xFF);

	Sprites_LoadTiles();
#ifdef __3DS__
	GUI_ChangeSelectionType(oldSelectionType);
	g_cursorSpriteID = g_cursorDefaultSpriteID;
	Sprites_SetMouseSprite(0, 0, g_sprites[g_cursorSpriteID]);
	if (g_selectionType == SELECTIONTYPE_MENTAT) {
		g_textDisplayNeedsUpdate = true;
		GUI_DrawInterfaceAndRadar(SCREEN_0);
	}
#else
	g_textDisplayNeedsUpdate = true;

	GUI_DrawInterfaceAndRadar(SCREEN_0);
#endif

	Music_Play(Tools_RandomLCG_Range(0, 5) + 8);

	return true;
}

/**
 * Show the Mentat screen.
 * @param spriteBuffer The buffer of the strings.
 * @param wsaFilename The WSA to show.
 * @param w The widgets to handle. Can be NULL for no widgets.
 * @return Return value of GUI_Widget_HandleEvents() or f__B4DA_0AB8_002A_AAB2() (latter when no widgets).
 */
uint16 GUI_Mentat_Show(char *stringBuffer, const char *wsaFilename, Widget *w)
{
	uint16 ret;

	Sprites_UnloadTiles();

	GUI_Mentat_Display(wsaFilename, g_playerHouseID);

	GFX_Screen_SetActive(SCREEN_1);

	Widget_SetAndPaintCurrentWidget(8);

	if (wsaFilename != NULL) {
		void *wsa;

		wsa = WSA_LoadFile(wsaFilename, GFX_Screen_Get_ByIndex(SCREEN_2), GFX_Screen_GetSize_ByIndex(SCREEN_2), false);
		WSA_DisplayFrame(wsa, 0, g_curWidgetXBase * 8, g_curWidgetYBase, SCREEN_1);
		WSA_Unload(wsa);
	}

	GUI_DrawSprite(SCREEN_1, g_sprites[397 + g_playerHouseID * 15], g_shoulderLeft, g_shoulderTop, 0, 0);
	GFX_Screen_SetActive(SCREEN_0);

	GUI_Mouse_Hide_Safe();
	GUI_Screen_Copy(0, 0, 0, 0, SCREEN_WIDTH / 8, SCREEN_HEIGHT, SCREEN_1, SCREEN_0);
	GUI_Mouse_Show_Safe();

	GUI_SetPaletteAnimated(g_palette1, 15);

	ret = GUI_Mentat_Loop(wsaFilename, NULL, stringBuffer, true, NULL);

	if (w != NULL) {
#ifdef __3DS__
		GUI_3DS_SetMentatButtons(w);
#endif
		do {
#ifndef __3DS__
			GUI_Widget_DrawAll(w);
#endif
			ret = GUI_Widget_HandleEvents(w);
#ifdef __3DS__
			ret = GUI_3DS_MentatEvent(ret);
#endif
			GUI_PaletteAnimate();
			GUI_Mentat_Animation(0);

			sleepIdle();
		} while ((ret & 0x8000) == 0);
	}

#ifdef __3DS__
	GUI_3DS_SetMentatButtons(NULL);
#endif
	Input_History_Clear();

	if (w != NULL) {
		/* reset palette and tiles */
		Load_Palette_Mercenaries();
		Sprites_LoadTiles();
	}

	return ret;
}

/**
 * Show the briefing screen.
 */
void GUI_Mentat_ShowBriefing(void)
{
	GUI_Mentat_ShowDialog(g_playerHouseID, g_campaignID * 4 + 4, g_scenario.pictureBriefing, g_table_houseInfo[g_playerHouseID].musicBriefing);
}

/**
 * Show the win screen.
 */
void GUI_Mentat_ShowWin(void)
{
	GUI_Mentat_ShowDialog(g_playerHouseID, g_campaignID * 4 + 5, g_scenario.pictureWin, g_table_houseInfo[g_playerHouseID].musicWin);
}

/**
 * Show the lose screen.
 */
void GUI_Mentat_ShowLose(void)
{
	GUI_Mentat_ShowDialog(g_playerHouseID, g_campaignID * 4 + 6, g_scenario.pictureLose, g_table_houseInfo[g_playerHouseID].musicLose);
}

/**
 * Display a mentat.
 * @param houseFilename Filename of the house.
 * @param houseID ID of the house.
 */
void GUI_Mentat_Display(const char *wsaFilename, uint8 houseID)
{
	char textBuffer[16];
	Screen oldScreenID;
	int i;

	snprintf(textBuffer, sizeof(textBuffer), "MENTAT%c.CPS", g_table_houseInfo[houseID].name[0]);
	Sprites_LoadImage(textBuffer, SCREEN_1, g_palette_998A);

	oldScreenID = GFX_Screen_SetActive(SCREEN_1);

	if (houseID == HOUSE_MERCENARY) {
		File_ReadBlockFile("BENE.PAL", g_palette1, 256 * 3);
	}

	memset(s_mentatSprites, 0, sizeof(s_mentatSprites));

	s_eyesLeft = s_eyesRight  = s_mentatSpritePositions[houseID][0];
	s_eyesTop  = s_eyesBottom = s_mentatSpritePositions[houseID][1];

	for (i = 0; i < 5; i++) {
		s_mentatSprites[0][i] = g_sprites[387 + houseID * 15 + i];
	}

	s_eyesRight  += Sprite_GetWidth(s_mentatSprites[0][0]);
	s_eyesBottom += Sprite_GetHeight(s_mentatSprites[0][0]);

	s_mouthLeft = s_mouthRight  = s_mentatSpritePositions[houseID][2];
	s_mouthTop  = s_mouthBottom = s_mentatSpritePositions[houseID][3];

	for (i = 0; i < 5; i++) {
		s_mentatSprites[1][i] = g_sprites[392 + houseID * 15 + i];
	}

	s_mouthRight  += Sprite_GetWidth(s_mentatSprites[1][0]);
	s_mouthBottom += Sprite_GetHeight(s_mentatSprites[1][0]);

	s_otherLeft = s_mentatSpritePositions[houseID][4];
	s_otherTop  = s_mentatSpritePositions[houseID][5];

	for (i = 0; i < 4; i++) {
		s_mentatSprites[2][i] = g_sprites[398 + houseID * 15 + i];
	}

	g_shoulderLeft = s_mentatSpritePositions[houseID][6];
	g_shoulderTop  = s_mentatSpritePositions[houseID][7];

	Widget_SetAndPaintCurrentWidget(8);

	if (wsaFilename != NULL) {
		void *wsa;

		wsa = WSA_LoadFile(wsaFilename, GFX_Screen_Get_ByIndex(SCREEN_2), GFX_Screen_GetSize_ByIndex(SCREEN_2), false);
		WSA_DisplayFrame(wsa, 0, g_curWidgetXBase * 8, g_curWidgetYBase, SCREEN_1);
		WSA_Unload(wsa);
	}

	GUI_DrawSprite(SCREEN_1, g_sprites[397 + houseID * 15], g_shoulderLeft, g_shoulderTop, 0, 0);
	GFX_Screen_SetActive(oldScreenID);
}

/**
 * Draw sprites and handle mouse in a mentat screen.
 * @param speakingMode If \c 1, the mentat is speaking.
 */
void GUI_Mentat_Animation(uint16 speakingMode)
{
	static uint32 movingEyesTimer = 0;      /* Timer when to change the eyes sprite. */
	static uint16 movingEyesSprite = 0;     /* Index in _mentatSprites of the displayed moving eyes. */
	static uint16 movingEyesNextSprite = 0; /* If not 0, it decides the movingEyesNextSprite */

	static uint32 movingMouthTimer = 0;
	static uint16 movingMouthSprite = 0;

	static uint32 movingOtherTimer = 0;
	static int16 otherSprite = 0;

	bool partNeedsRedraw;
	uint16 i;

	if (movingOtherTimer < g_timerGUI && !g_disableOtherMovement) {
		if (movingOtherTimer != 0) {
			uint8 *sprite;

			if (s_mentatSprites[2][1 + abs(otherSprite)] == NULL) {
				otherSprite = 1 - otherSprite;
			} else {
				otherSprite++;
			}

			sprite = s_mentatSprites[2][abs(otherSprite)];

			GUI_Mouse_Hide_InRegion(s_otherLeft, s_otherTop, s_otherLeft + Sprite_GetWidth(sprite), s_otherTop + Sprite_GetHeight(sprite));
			GUI_DrawSprite(SCREEN_0, sprite, s_otherLeft, s_otherTop, 0, 0);
			GUI_Mouse_Show_InRegion();
		}

		switch (g_playerHouseID) {
			case HOUSE_HARKONNEN:
				movingOtherTimer = g_timerGUI + 300 * 60;
				break;
			case HOUSE_ATREIDES:
				movingOtherTimer = g_timerGUI + 60 * Tools_RandomLCG_Range(1,3);
				break;
			case HOUSE_ORDOS:
				if (otherSprite != 0) {
					movingOtherTimer = g_timerGUI + 6;
				} else {
					movingOtherTimer = g_timerGUI + 60 * Tools_RandomLCG_Range(10, 19);
				}
				break;
			default:
				break;
		}
	}

	if (speakingMode == 1) {
		if (movingMouthTimer < g_timerGUI) {
			uint8 *sprite;

			movingMouthSprite = Tools_RandomLCG_Range(0, 4);
			sprite = s_mentatSprites[1][movingMouthSprite];

			GUI_Mouse_Hide_InRegion(s_mouthLeft, s_mouthTop, s_mouthLeft + Sprite_GetWidth(sprite), s_mouthTop + Sprite_GetHeight(sprite));
			GUI_DrawSprite(SCREEN_0, sprite, s_mouthLeft, s_mouthTop, 0, 0);
			GUI_Mouse_Show_InRegion();

			switch (movingMouthSprite) {
				case 0:
					movingMouthTimer = g_timerGUI + Tools_RandomLCG_Range(7, 30);
					break;
				case 1:
				case 2:
				case 3:
					movingMouthTimer = g_timerGUI + Tools_RandomLCG_Range(6, 10);
					break;
				case 4:
					movingMouthTimer = g_timerGUI + Tools_RandomLCG_Range(5, 6);
					break;
				default:
					break;
			}
		}
	} else {
		partNeedsRedraw = false;

		if (Input_Test(0x41) == 0 && Input_Test(0x42) == 0) {
			if (movingMouthSprite != 0) {
				movingMouthSprite = 0;
				movingMouthTimer = 0;
				partNeedsRedraw = true;
			}
		} else if (Mouse_InsideRegion(s_mouthLeft, s_mouthTop, s_mouthRight, s_mouthBottom) != 0) {
			if (movingMouthTimer != 0xFFFFFFFF) {
				movingMouthTimer = 0xFFFFFFFF;
				movingMouthSprite = Tools_RandomLCG_Range(1, 4);
				partNeedsRedraw = true;
			}
		} else {
			if (movingMouthSprite != 0) {
				movingMouthSprite = 0;
				movingMouthTimer = 0;
				partNeedsRedraw = true;
			}
		}

		if (partNeedsRedraw) {
			uint8 *sprite;

			sprite = s_mentatSprites[1][movingMouthSprite];

			GUI_Mouse_Hide_InRegion(s_mouthLeft, s_mouthTop, s_mouthLeft + Sprite_GetWidth(sprite), s_mouthTop + Sprite_GetHeight(sprite));
			GUI_DrawSprite(SCREEN_0, sprite, s_mouthLeft, s_mouthTop, 0, 0);
			GUI_Mouse_Show_InRegion();
		}
	}

	partNeedsRedraw = false;

	if (Input_Test(0x41) != 0 || Input_Test(0x42) != 0) {
		if (Mouse_InsideRegion(s_eyesLeft, s_eyesTop, s_eyesRight, s_eyesBottom) != 0) {
			if (movingEyesSprite != 0x4) {
				partNeedsRedraw = true;
				movingEyesSprite = (movingEyesSprite == 3) ? 4 : 3;
				movingEyesNextSprite = 0;
				movingEyesTimer = 0;
			}

			if (partNeedsRedraw) {
				uint8 *sprite;

				sprite = s_mentatSprites[0][movingEyesSprite];

				GUI_Mouse_Hide_InRegion(s_eyesLeft, s_eyesTop, s_eyesLeft + Sprite_GetWidth(sprite), s_eyesTop + Sprite_GetHeight(sprite));
				GUI_DrawSprite(SCREEN_0, sprite, s_eyesLeft, s_eyesTop, 0, 0);
				GUI_Mouse_Show_InRegion();
			}

			return;
		}
	}

	if (Mouse_InsideRegion((int16)s_eyesLeft - 16, (int16)s_eyesTop - 8, s_eyesRight + 16, s_eyesBottom + 24) != 0) {
		if (Mouse_InsideRegion((int16)s_eyesLeft - 8, s_eyesBottom, s_eyesRight + 8, SCREEN_HEIGHT - 1) != 0) {
			i = 3;
		} else {
			if (Mouse_InsideRegion(s_eyesRight, (int16)s_eyesTop - 8, s_eyesRight + 16, s_eyesBottom + 8) != 0) {
				i = 2;
			} else {
				i = (Mouse_InsideRegion((int16)s_eyesLeft - 16, (int16)s_eyesTop - 8, s_eyesLeft, s_eyesBottom + 8) == 0) ? 0 : 1;
			}
		}

		if (i != movingEyesSprite) {
			partNeedsRedraw = true;
			movingEyesSprite = i;
			movingEyesNextSprite = 0;
			movingEyesTimer = g_timerGUI;
		}
	} else {
		if (movingEyesTimer >= g_timerGUI) return;

		partNeedsRedraw = true;
		if (movingEyesNextSprite != 0) {
			movingEyesSprite = movingEyesNextSprite;
			movingEyesNextSprite = 0;

			if (movingEyesSprite != 4) {
				movingEyesTimer = g_timerGUI + Tools_RandomLCG_Range(20, 180);
			} else {
				movingEyesTimer = g_timerGUI + Tools_RandomLCG_Range(12, 30);
			}
		} else {
			i = 0;
			switch (speakingMode) {
				case 0:
					i = Tools_RandomLCG_Range(0, 7);
					if (i > 5) {
						i = 1;
					} else {
						if (i == 5) {
							i = 4;
						}
					}
					break;

				case 1:
					if (movingEyesSprite != ((!g_interrogation) ? 0 : 3)) {
						i = 0;
					} else {
						i = Tools_RandomLCG_Range(0, 17);
						if (i > 9) {
							i = 0;
						} else {
							if (i >= 5) {
								i = 4;
							}
						}
					}
					break;

				default:
					i = Tools_RandomLCG_Range(0, 15);
					if (i > 10) {
						i = 2;
					} else {
						if (i >= 5) {
							i = 4;
						}
					}
					break;
			}

			if ((i == 2 && movingEyesSprite == 1) || (i == 1 && movingEyesSprite == 2)) {
				movingEyesNextSprite = i;
				movingEyesSprite = 0;
				movingEyesTimer = g_timerGUI + Tools_RandomLCG_Range(1, 5);
			} else {
				if (i != movingEyesSprite && (i == 4 || movingEyesSprite == 4)) {
					movingEyesNextSprite = i;
					movingEyesSprite = 3;
					movingEyesTimer = g_timerGUI;
				} else {
					movingEyesSprite = i;
					if (i != 4) {
						movingEyesTimer = g_timerGUI + Tools_RandomLCG_Range(15, 180);
					} else {
						movingEyesTimer = g_timerGUI + Tools_RandomLCG_Range(6, 60);
					}
				}
			}

			if (g_interrogation && movingEyesSprite == 0) movingEyesSprite = 3;
		}
	}

	if (partNeedsRedraw) {
		uint8 *sprite;

		sprite = s_mentatSprites[0][movingEyesSprite];

		GUI_Mouse_Hide_InRegion(s_eyesLeft, s_eyesTop, s_eyesLeft + Sprite_GetWidth(sprite), s_eyesTop + Sprite_GetHeight(sprite));
		GUI_DrawSprite(SCREEN_0, sprite, s_eyesLeft, s_eyesTop, 0, 0);
		GUI_Mouse_Show_InRegion();
	}
}

/**
 * Select a new subject, move the list of help subjects displayed, if necessary.
 * @param difference Number of subjects to jump.
 */
void GUI_Mentat_SelectHelpSubject(int16 difference)
{
	if (difference > 0) {
		if (difference + s_topHelpList + 11 > s_numberHelpSubjects) {
			difference = s_numberHelpSubjects - (s_topHelpList + 11);
		}
		s_topHelpList += difference;

		while (difference-- != 0) {
			s_helpSubjects = String_NextString(s_helpSubjects);
		}
		return;
	}

	if (difference < 0) {
		difference = -difference;

		if ((int16)s_topHelpList < difference) {
			difference = s_topHelpList;
		}

		s_topHelpList -= difference;

		while (difference-- != 0) {
			s_helpSubjects = String_PrevString(s_helpSubjects);
		}
		return;
	}
}

/** Create the widgets of the mentat help screen. */
void GUI_Mentat_Create_HelpScreen_Widgets(void)
{
	static char empty[2] = "";
	uint16 ypos;
	Widget *w;
	int i;

	if (g_widgetMentatScrollbar != NULL) {
		GUI_Widget_Free_WithScrollbar(g_widgetMentatScrollbar);
		g_widgetMentatScrollbar = NULL;
	}

	free(g_widgetMentatScrollUp); g_widgetMentatScrollUp = NULL;
	free(g_widgetMentatScrollDown); g_widgetMentatScrollDown = NULL;

	g_widgetMentatTail = NULL;
	ypos = 8;

	w = (Widget *)GFX_Screen_Get_ByIndex(SCREEN_2);

	memset(w, 0, 13 * sizeof(Widget));

	for (i = 0; i < 13; i++) {
		w->index = i + 2;

		memset(&w->flags, 0, sizeof(w->flags));
		w->flags.buttonFilterLeft = 9;
		w->flags.buttonFilterRight = 1;

		w->clickProc = &GUI_Mentat_List_Click;

		w->drawParameterDown.text     = empty;
		w->drawParameterSelected.text = empty;
		w->drawParameterNormal.text   = empty;

		w->drawModeNormal = DRAW_MODE_TEXT;

		memset(&w->state, 0, sizeof(w->state));

		w->offsetX        = 24;
		w->offsetY        = ypos;
		w->width          = 0x88;
		w->height         = 8;
		w->parentID       = 8;

		if (g_widgetMentatTail != NULL) {
			g_widgetMentatTail = GUI_Widget_Link(g_widgetMentatTail, w);
		} else {
			g_widgetMentatTail = w;
		}

		ypos += 8;
		w++;
	}

	GUI_Widget_MakeInvisible(g_widgetMentatTail);
	GUI_Widget_MakeInvisible(w - 1);

	g_widgetMentatScrollbar = GUI_Widget_Allocate_WithScrollbar(15, 8, 168, 24, 8, 72, &GUI_Mentat_ScrollBar_Draw);

	g_widgetMentatTail = GUI_Widget_Link(g_widgetMentatTail, g_widgetMentatScrollbar);

	g_widgetMentatScrollDown = GUI_Widget_AllocateScrollBtn(16, 0, 168, 96, g_sprites[385], g_sprites[386], GUI_Widget_Get_ByIndex(g_widgetMentatTail, 15), true);
	g_widgetMentatScrollDown->shortcut  = 0;
	g_widgetMentatScrollDown->shortcut2 = 0;
	g_widgetMentatScrollDown->parentID  = 8;
	g_widgetMentatTail = GUI_Widget_Link(g_widgetMentatTail, g_widgetMentatScrollDown);

	g_widgetMentatScrollUp = GUI_Widget_AllocateScrollBtn(17, 0, 168, 16, g_sprites[383], g_sprites[384], GUI_Widget_Get_ByIndex(g_widgetMentatTail, 15), false);
	g_widgetMentatScrollUp->shortcut  = 0;
	g_widgetMentatScrollUp->shortcut2 = 0;
	g_widgetMentatScrollUp->parentID  = 8;
	g_widgetMentatTail = GUI_Widget_Link(g_widgetMentatTail, g_widgetMentatScrollUp);

	g_widgetMentatTail = GUI_Widget_Link(g_widgetMentatTail, g_widgetMentatFirst);

	GUI_Widget_Draw(g_widgetMentatFirst);
}

static void GUI_Mentat_ShowHelp(void)
{
	struct {
		uint8  notused[8];
		uint32 length;
	} info;
	uint8 *subject;
	uint16 i;
	bool noDesc;
	uint8 fileID;
	uint32 offset;
	char *compressedText;
	char *desc;
	char *picture;
	char *text;
	bool loopAnimation;

	subject = s_helpSubjects;

	for (i = 0; i < s_selectedHelpSubject; i++) subject = String_NextString(subject);

	noDesc = (subject[5] == '0');	/* or no WSA file ? */
	/* subject + 1 is odd for half the entries : read the offset byte by byte,
	 * a misaligned uint32 access is an address error on 68000 */
	offset = READ_BE_UINT32(subject + 1);

#ifdef __3DS__
	/* Pause the help list renderer while SCREEN_1 is reused for compressed text and WSA frames. */
	g_3dsMentatHelpActive = false;

	if (offset == 0xFFFFFFFFu) {
		static const char changelogEN[] =
			"ENHANCED BALANCE (Toggle in Settings: Balance)\r\r"
			"CONTROLS & QOL: Combat Move acts as Attack-Move. "
			"Harvesters pick the closest safe spice field and avoid enemy turrets. "
			"Nearest free Carryall responds, and damaged vehicles gain a Carryall Repair button. "
			"Sandworms give a one-time Wormsign alert and radar ping when spotted.\r\r"
			"ECONOMY & BASE: Concrete slabs build instantly. Silos hold 2000 credits. "
			"Spice Blooms spawn more often after level 3. Once per mission, if you lose all Harvesters and cannot buy one "
			"(no Heavy Factory or <300 credits), your House loans a Harvester in 30s (first load repays debt). "
			"Starport is 15-20% cheaper (max stock 4). MCV costs 550 and deploys on any rock.\r\r"
			"PALACE & STEALTH: Own stealthed units are semi-transparent; enemies only see a moving shimmer unless within 1 tile or near turrets. "
			"Atreides Fremen drop on any unveiled tile (3 stealthed rocket squads, +20% damage; 1 indestructible 10s Thumper summons 1 Sandworm). "
			"Ordos Saboteur walks safely on Move, destroys buildings with splash, and Outpost sabotage disables enemy radar while revealing units. "
			"Harkonnen Death Hand is more accurate with a longer cooldown.\r\r"
			"TERRAIN & INFANTRY: Infantry on Rock gain -25% cover vs projectiles and 45% crush dodge, while open sand gives no cover (15% dodge). "
			"Light Infantry run faster (countering Troopers & Saboteurs up close), while bullets bounce off heavy tank armor & buildings (-45%). "
			"Rocket Troopers run slower and deal anti-armor (+35%) & anti-air (+45%) rocket damage beyond 2 tiles, switching to SMGs up close.\r\r"
			"VEHICLES & ARTILLERY: Trike/Raider machine guns shred infantry (+65%) but bounce off heavy tanks (-45%). "
			"Quad fires light AP pods (+35% vs infantry, +25% vs Trikes/Launchers/Harvesters). "
			"Combat Tank is faster, stronger (30 dmg), accurate on the move, and counters light vehicles & Launchers (+25%). "
			"Siege Tank fires farther (range 6) with HE shells (+35% vs buildings & infantry), losing accuracy while moving. "
			"Launcher (range 9, min 3) deals +20% to buildings & turrets, missing fast Trikes.\r\r"
			"HOUSES, AIR & DEFENSES: Atreides +20% sight; Sonic Tank has 140 HP and no friendly fire (85% vs heavy armor). "
			"Ordos +20% speed; Deviator costs 550 (140 HP), locks vehicles 30s until hit, and poisons enemy infantry. "
			"Harkonnen tanks gain +18% HP & damage (-15% speed, +15% cost except Devastator at 800, which gains +20% vs heavy armor & buildings and a 5s destruct fuse). "
			"Ornithopters (45 HP, 6 rockets) resist bullets (-50%) and rearm at High Tech Factory. "
			"Walls have 150 HP (5-tile drag); turrets shoot over allied walls; Gun Turret (100 cr.) counters infantry/light; Rocket Turret counters air and requires power.";

		static const char changelogLT[] =
			"PATOBULINTAS BALANSAS (Perjungiama Settings: Balansas)\r\r"
			"VALDYMAS IR QOL: Kovinių vienetų ėjimas veikia kaip Attack-Move. "
			"Harvesteriai renkasi artimiausią saugų prieskonių lauką ir vengia bokštelių. "
			"Remontui atskrenda artimiausias Carryall, o apgadinta technika turi Carryall remonto mygtuką. "
			"Pasirodžius kirmėlei vieną kartą duodamas Wormsign įspėjimas ir žyma radare.\r\r"
			"EKONOMIKA IR BAZĖ: Betono plokštės pastatomos akimirksniu. Saugyklų talpa 2000. "
			"Po 3 misijos dažniau atsiranda Spice Bloom. Kartą per misiją, netekus visų Harvesterių ir negalint nusipirkti "
			"(nėra Heavy Factory arba <300 kr.), šeima po 30s paskolina naują (pirmas krovinys grąžina skolą). "
			"Starport 15-20% pigesnis (iki 4 vnt.). MCV kainuoja 550 ir išsiskleidžia ant bet kokios uolos.\r\r"
			"PALACE IR STEALTH: Jūsų nematomi vienetai rodomi pusiau skaidrūs, priešas mato tik virpėjimą judant (atidengia bokšteliai arba vienetai per 1 lang.). "
			"Atreides Fremenai išlenda pasirinktoje atidengtoje vietoje (3 nematomi būriai, +20% žalos; 1 nesunaikinamas 10s Thumperis iškviečia 1 kirmėlę). "
			"Ordos Saboteur ramiai eina per Move, sunaikina pastatą su žala aplink, o Outpost diversija išjungia priešo radarą ir atidengia jo vienetus. "
			"Harkonnen Death Hand tikslesnė, bet kraunasi ilgiau.\r\r"
			"VIETOVĖ IR PĖSTININKAI: Pėstininkai ant uolų gauna -25% priedangą nuo ugnies ir 45% šansą išsisukti nuo vikšrų, o atvirame smėlyje priedangos neturi (15%). "
			"Light Infantry bėga greičiau ir naikina raketininkus bei diversantus (+40%), bet jų kulkos atšoka nuo tankų šarvų ir pastatų (-45%). "
			"Rocket Troopers lėtesni: iš toli (>2 lang.) muša šarvus (+35%) ir lėktuvus (+45%) raketomis, o prisileidę per <=2 lang. pereina prie automatų.\r\r"
			"TECHNIKA IR ARTILERIJA: Trike/Raider kulkosvaidžiai pjauna pėstininkus (+65%), bet atšoka nuo tankų ir pastatų (-45%). "
			"Quad šaudo lengvomis AP kasetėmis (+35% prieš pėstininkus, +25% prieš Trike/Launcher/Harvester). "
			"Combat Tank greitesnis, stipresnis (30 žalos), tikslus judėdamas ir naikina lengvąją techniką bei Launcher (+25%). "
			"Siege Tank šaudo toliau (6 lang.) fugasais (+35% prieš pastatus ir pėstininkus), bet netikslus judėdamas. "
			"Launcher (9 lang., min. 3) daro +20% pastatams ir bokšteliams, bet nepataiko į greitus Trike.\r\r"
			"ŠEIMOS, ORAS IR GYNYBA: Atreides +20% matomumas; Sonic Tank turi 140 HP, nežeidžia savų (85% prieš sunkiuosius tankus). "
			"Ordos +20% greitis; Deviator kainuoja 550 (140 HP), perima techniką 30s iki smūgio, o pėstininkus nuodija dujomis. "
			"Harkonnen tankai turi +18% HP ir žalos (-15% greitis, +15% kaina, išskyrus Devastator už 800 kr., kuris daro +20% tankams/pastatams ir turi 5s sprogimo laikmatį). "
			"Ornitopteriai (45 HP, 6 raketos) atsparūs kulkoms (-50%) ir pasipildo High Tech Factory. "
			"Sienos 150 HP (iki 5 lang.); bokšteliai šaudo per savas sienas; Gun Turret (100 kr.) prieš pėstininkus/Trike; Rocket Turret prieš lėktuvus ir reikalauja elektros.";

		ReadBuffer_EnsureAllocated();
		const char *srcTxt = (g_config.language == LANGUAGE_LITHUANIAN) ? changelogLT : changelogEN;
		strncpy(g_readBuffer, srcTxt, g_readBufferSize - 1);
		((char *)g_readBuffer)[g_readBufferSize - 1] = '\0';

		picture = g_scenario.pictureBriefing;
		desc    = NULL;
		text    = (char *)g_readBuffer;
		loopAnimation = true;

		GUI_Mentat_Loop(picture, desc, text, loopAnimation, g_widgetMentatFirst);

		GUI_Widget_MakeNormal(g_widgetMentatFirst, false);
		GUI_Mentat_LoadHelpSubjects(false);
		GUI_Mentat_Create_HelpScreen_Widgets();
		GUI_Mentat_Draw(true);
		GUI_3DS_SetMentatButtons(NULL);
		g_3dsMentatHelpActive = true;
		return;
	}
#endif

	fileID = ChunkFile_Open(s_mentatFilename);
	ChunkFile_Read(fileID, HTOBE32(CC_INFO), &info, 12);
	ChunkFile_Close(fileID);

	info.length = HTOBE32(info.length);

	ReadBuffer_EnsureAllocated();

	text = g_readBuffer;
	compressedText = GFX_Screen_Get_ByIndex(SCREEN_1);

	fileID = File_Open(s_mentatFilename, FILE_MODE_READ);
	File_Seek(fileID, offset, 0);
	File_Read(fileID, compressedText, info.length);
	String_DecompressAndTranslate(compressedText, text, g_readBufferSize);
	File_Close(fileID);

	/* skip WSA file name (or string index) */
	while (*text != '*' && *text != '?') text++;

	loopAnimation = (*text == '*') ? true : false;

	*text++ = '\0';

	if (noDesc) {
		uint16 index;

		picture = g_scenario.pictureBriefing;
		desc    = NULL;
		text    = (char *)g_readBuffer;

		index = *text - 44 + g_campaignID * 4 + STR_HOUSE_HARKONNENFROM_THE_DARK_WORLD_OF_GIEDI_PRIME_THE_SAVAGE_HOUSE_HARKONNEN_HAS_SPREAD_ACROSS_THE_UNIVERSE_A_CRUEL_PEOPLE_THE_HARKONNEN_ARE_RUTHLESS_TOWARDS_BOTH_FRIEND_AND_FOE_IN_THEIR_FANATICAL_PURSUIT_OF_POWER + g_playerHouseID * 40;

		strncpy(g_readBuffer, String_Get_ByIndex(index), g_readBufferSize);
	} else {
		picture = (char *)g_readBuffer;
		desc    = text;

		while (*text != '\0' && *text != 0xC) text++;
		if (*text != '\0') *text++ = '\0';

		if (g_config.language == LANGUAGE_LITHUANIAN) {
			const char *lt = Strings_LT_LookupMentatDesc(picture);
			if (lt != NULL) {
				size_t used = (size_t)(desc - (char *)g_readBuffer);
				if (used < g_readBufferSize) {
					strncpy(desc, lt, g_readBufferSize - used - 1);
					((char *)g_readBuffer)[g_readBufferSize - 1] = '\0';
					text = desc;
					while (*text != '\0' && *text != 0xC) text++;
					if (*text != '\0') *text++ = '\0';
				}
			}
		}
	}

	GUI_Mentat_Loop(picture, desc, text, loopAnimation, g_widgetMentatFirst);

	GUI_Widget_MakeNormal(g_widgetMentatFirst, false);

	GUI_Mentat_LoadHelpSubjects(false);

	GUI_Mentat_Create_HelpScreen_Widgets();

	GUI_Mentat_Draw(true);

#ifdef __3DS__
	/* Drop the stale button list so the help list gets normal menu input again. */
	GUI_3DS_SetMentatButtons(NULL);
	g_3dsMentatHelpActive = true;
#endif
}

/**
 * Handles Click event for list in mentat window.
 *
 * @param w The widget.
 */
bool GUI_Mentat_List_Click(Widget *w)
{
	uint16 index;
	Widget *w2;

	index = s_selectedHelpSubject + 3;

	if (w->index != index) {
		w2 = GUI_Widget_Get_ByIndex(g_widgetMentatTail, index);

		GUI_Widget_MakeNormal(w, false);
		GUI_Widget_MakeNormal(w2, false);

		if (w2->stringID == 0x31) {
			w2->fgColourDown   = 15;
			w2->fgColourNormal = 15;

			GUI_Widget_Draw(w2);
		}

		if (w->stringID == 0x31) {
			w->fgColourDown   = 8;
			w->fgColourNormal = 8;

			GUI_Widget_Draw(w);
		}

		s_selectedHelpSubject = w->index - 3;
		return true;
	}

	if ((w->state.buttonState & 0x11) == 0 && !s_selectMentatHelp) return true;

	if (w->stringID != 0x31) return true;

	GUI_Widget_MakeNormal(w, false);

	GUI_Mentat_ShowHelp();

	GUI_Mentat_Draw(true);

	Input_HandleInput(0x841);
	Input_HandleInput(0x842);
	return false;
}

void GUI_Mentat_ScrollBar_Draw(Widget *w)
{
	GUI_Mentat_SelectHelpSubject(GUI_Get_Scrollbar_Position(w) - s_topHelpList);
	GUI_Mentat_Draw(false);
}

static bool GUI_Mentat_DrawInfo(char *text, uint16 left, uint16 top, uint16 height, uint16 skip, int16 lines, uint16 flags)
{
	Screen oldScreenID;

	if (lines <= 0) return false;

	oldScreenID = GFX_Screen_SetActive(SCREEN_2);

	while (skip-- != 0) text += strlen(text) + 1;

	while (lines-- != 0) {
		if (*text != '\0') GUI_DrawText_Wrapper(text, left, top, g_curWidgetFGColourBlink, 0, flags);
		top += height;
		text += strlen(text) + 1;
	}

	GFX_Screen_SetActive(oldScreenID);

	return true;
}

uint16 GUI_Mentat_Loop(const char *wsaFilename, char *pictureDetails, char *text, bool loopAnimation, Widget *w)
{
	Screen oldScreenID;
	uint16 oldWidgetID;
	void *wsa;
	uint16 descLines;
	bool dirty;
	bool done;
	bool textDone;
	uint16 frame;
	uint32 descTick;
	uint16 mentatSpeakingMode;
	uint16 result;
	uint32 textTick;
	uint32 textDelay;
	uint16 lines;
	uint16 textLines;
	uint16 step;

#ifdef __3DS__
	bool isHelpDetail = (w != NULL && w->next == NULL && w->drawParameterNormal.spriteID == 377);
	GUI_3DS_SetMentatButtons(w);
	GUI_3DS_SetMentatHasMore(false);
#endif
	dirty = false;
	textTick = 0;
	textDelay = 0;

	oldWidgetID = Widget_SetCurrentWidget(8);
	oldScreenID = GFX_Screen_SetActive(SCREEN_2);

	wsa = NULL;

	if (wsaFilename != NULL) {
		wsa = WSA_LoadFile(wsaFilename, GFX_Screen_Get_ByIndex(SCREEN_1), GFX_Screen_GetSize_ByIndex(SCREEN_1), false);
	}

	step = 0;
	if (wsa == NULL) {
		Widget_PaintCurrentWidget();
		step = 1;
	}
#ifdef __3DS__
	else if (isHelpDetail) {
		step = 1;
	}
#endif

	GUI_DrawText_Wrapper(NULL, 0, 0, 0, 0, 0x31);

	descLines = GUI_SplitText(pictureDetails, (g_curWidgetWidth << 3) + 10, '\0');

	GUI_DrawText_Wrapper(NULL, 0, 0, 0, 0, 0x32);

	textLines = GUI_Mentat_SplitText(text, 304);

	mentatSpeakingMode = 2;
	lines = 0;
	frame = 0;
	g_timerTimeout = 0;
#ifdef __3DS__
	descTick = isHelpDetail ? g_timerGUI : (g_timerGUI + 30);
#else
	descTick = g_timerGUI + 30;
#endif

	Input_History_Clear();

	textDone = (textLines == 0);
#ifdef __3DS__
	if (isHelpDetail) GUI_3DS_SetMentatHasMore(textLines > 1);
#endif
	result = 0;
	for (done = false; !done; sleepIdle()) {
		uint16 key;

		GFX_Screen_SetActive(SCREEN_0);

		key = GUI_Widget_HandleEvents(w);
#ifdef __3DS__
		if (w != NULL) key = GUI_3DS_MentatEvent(key);
		if (isHelpDetail) {
			/* B or Escape leaves Mentat detail immediately from any animation/text step. */
			if (key == 0x8002 || (key & 0xFF) == 0x01 || (key & 0xFF) == 0x1B) {
				GUI_3DS_SetSubtitle(NULL);
				GUI_3DS_SetMentatHasMore(false);
				result = 0x8002;
				done = true;
				break;
			}
			/* A / Space / Enter advances to the next description chunk while more remain. */
			if (key == 0x8001 || ((key & 0x800) == 0 && ((key & 0xFF) == 0x2B || (key & 0xFF) == 0x3D || (key & 0xFF) == 0x1C))) {
				if (step < 2) {
					lines = descLines;
					dirty = true;
					step = (text != NULL) ? 2 : 4;
					key = 0;
				} else if (!textDone) {
					key = 1;
				} else {
					GUI_3DS_SetSubtitle(NULL);
					GUI_3DS_SetMentatHasMore(false);
					result = 0x8001;
					done = true;
					break;
				}
			}
		}
#endif

		GUI_PaletteAnimate();

		if (key != 0) {
			if ((key & 0x800) == 0) {
				if (w != NULL) {
					if ((key & 0x8000) != 0 && result == 0) result = key;
				} else {
					if (textDone) result = key;
				}
			} else {
				key = 0;
			}
		}

		switch (step) {
			case 0:
				if (key == 0) break;
				step = 1;
				/* FALL-THROUGH */

			case 1:
				if (key != 0) {
					if (result != 0) {
						step = 5;
						break;
					}
					lines = descLines;
					dirty = true;
				} else {
					if (g_timerGUI > descTick) {
#ifdef __3DS__
						descTick = g_timerGUI + (isHelpDetail ? 6 : 15);
#else
						descTick = g_timerGUI + 15;
#endif
						lines++;
						dirty = true;
					}
				}

				if (lines < descLines && lines <= 12) break;

				step = (text != NULL) ? 2 : 4;
				lines = descLines;
				break;

			case 2:
				GUI_Mouse_Hide_InRegion(0, 0, SCREEN_WIDTH, 40);
				GUI_Screen_Copy(0, 0, 0, 160, SCREEN_WIDTH / 8, 40, SCREEN_0, SCREEN_2);
				GUI_Mouse_Show_InRegion();

				step = 3;
				key = 1;
				/* FALL-THROUGH */

			case 3:
				if (mentatSpeakingMode == 2 && textTick < g_timerGUI) {
#ifdef __3DS__
					if (isHelpDetail && textDone) {
						mentatSpeakingMode = 0;
					} else {
						key = 1;
					}
#else
					key = 1;
#endif
				}

				if ((key != 0 && textDone) || result != 0) {
					GUI_Mouse_Hide_InRegion(0, 0, SCREEN_WIDTH, 40);
					GUI_Screen_Copy(0, 160, 0, 0, SCREEN_WIDTH / 8, 40, SCREEN_2, SCREEN_0);
					GUI_Mouse_Show_InRegion();
#ifdef __3DS__
					GUI_3DS_SetSubtitle(NULL);
					GUI_3DS_SetMentatHasMore(false);
#endif

					step = 4;
					mentatSpeakingMode = 0;
					break;
				}

				if (key != 0) {
					GUI_Screen_Copy(0, 160, 0, 0, SCREEN_WIDTH / 8, 40, SCREEN_2, SCREEN_2);

					if (textLines-- != 0) {
						GFX_Screen_SetActive(SCREEN_2);
						GUI_DrawText_Wrapper(text, 4, 1, g_curWidgetFGColourBlink, 0, 0x32);
#ifdef __3DS__
						GUI_3DS_SetSubtitle(text);
#endif
						mentatSpeakingMode = 1;
#ifdef __3DS__
						if (isHelpDetail) {
							textDelay = (uint32)strlen(text) * 2;
							if (textDelay < 150) textDelay = 150;
							if (textDelay > 360) textDelay = 360;
						} else {
							textDelay = (uint32)strlen(text) * 4;
						}
#else
						textDelay = (uint32)strlen(text) * 4;
#endif
						textTick = g_timerGUI + textDelay;

						if (textLines != 0) {
							while (*text++ != '\0') {}
						} else {
							textDone = true;
						}
#ifdef __3DS__
						if (isHelpDetail) GUI_3DS_SetMentatHasMore(!textDone);
#endif

						GFX_Screen_SetActive(SCREEN_0);
					}

#ifndef __3DS__
					GUI_Mouse_Hide_InRegion(0, 0, SCREEN_WIDTH, 40);
					GUI_Screen_Copy(0, 0, 0, 0, SCREEN_WIDTH / 8, 40, SCREEN_2, SCREEN_0);
					GUI_Mouse_Show_InRegion();
#endif
					break;
				}

				if (mentatSpeakingMode == 0 || textTick > g_timerGUI) break;

				mentatSpeakingMode = 2;
#ifdef __3DS__
				textTick += isHelpDetail ? (textDelay / 2) : (textDelay + textDelay / 2);
#else
				textTick += textDelay + textDelay / 2;
#endif
				break;

			case 4:
				if (result != 0 || w == NULL) step = 5;
				break;

			case 5:
				dirty = true;
				done = true;
				break;

			default: break;
		}

		GUI_Mentat_Animation(mentatSpeakingMode);

		if (wsa != NULL && g_timerTimeout == 0) {
			g_timerTimeout = 7;

			do {
				if (step == 0 && frame > 4) step = 1;

				if (!WSA_DisplayFrame(wsa, frame++, g_curWidgetXBase << 3, g_curWidgetYBase, SCREEN_2)) {
					if (step == 0) step = 1;

					if (loopAnimation) {
						frame = 0;
					} else {
						WSA_Unload(wsa);
						wsa = NULL;
					}
				}
			} while (frame == 0);
			dirty = true;
		}

		if (!dirty) continue;

		GUI_Mentat_DrawInfo(pictureDetails, (g_curWidgetXBase << 3) + 5, g_curWidgetYBase + 3, 8, 0, lines, 0x31);

		GUI_DrawSprite(SCREEN_2, g_sprites[397 + g_playerHouseID * 15], g_shoulderLeft, g_shoulderTop, 0, 0);
		GUI_Mouse_Hide_InWidget(g_curWidgetIndex);
		GUI_Screen_Copy(g_curWidgetXBase, g_curWidgetYBase, g_curWidgetXBase, g_curWidgetYBase, g_curWidgetWidth, g_curWidgetHeight, SCREEN_2, SCREEN_0);
		GUI_Mouse_Show_InWidget();
		dirty = false;
	}

	if (wsa != NULL) WSA_Unload(wsa);

	GFX_Screen_SetActive(SCREEN_2);
	GUI_DrawSprite(SCREEN_2, g_sprites[397 + g_playerHouseID * 15], g_shoulderLeft, g_shoulderTop, 0, 0);
	GUI_Mouse_Hide_InWidget(g_curWidgetIndex);
	GUI_Screen_Copy(g_curWidgetXBase, g_curWidgetYBase, g_curWidgetXBase, g_curWidgetYBase, g_curWidgetWidth, g_curWidgetHeight, SCREEN_2, SCREEN_0);
	GUI_Mouse_Show_InWidget();
	Widget_SetCurrentWidget(oldWidgetID);
	GFX_Screen_SetActive(oldScreenID);

	Input_History_Clear();

#ifdef __3DS__
	GUI_3DS_SetSubtitle(NULL);
	GUI_3DS_SetMentatHasMore(false);
	GUI_3DS_SetMentatButtons(NULL);
#endif
	return result;
}

uint16 GUI_Mentat_SplitText(char *str, uint16 maxWidth)
{
	uint16 lines = 0;
	uint16 height = 0;

	if (str == NULL) return 0;

	while (*str != '\0') {
		uint16 width = 0;
		char *lastSpace = NULL;

		while (width < maxWidth && *str != '.' && *str != '!' && *str != '?' && *str != '\0' && *str != '\r') {
			const char *p = str;
			unsigned char base = Font_NextChar(&p, NULL);
			if (base == ' ') lastSpace = str;
			width += Font_GetCharWidth(base);
			str = (char *)p;
		}

		if (width >= maxWidth && lastSpace != NULL) {
			str = lastSpace;
		}

		height++;

#ifdef __3DS__
		/* Bottom screen fits full sentences cleanly instead of breaking mid-sentence at 3 lines. */
		if ((*str != '\0' && (*str == '.' || *str == '!' || *str == '?' || *str == '\r')) || height >= 6) {
#else
		if ((*str != '\0' && (*str == '.' || *str == '!' || *str == '?' || *str == '\r')) || height >= 3) {
#endif
			while (*str != '\0' && (*str == ' ' || *str == '.' || *str == '!' || *str == '?' || *str == '\r')) str++;

			if (*str != '\0') str[-1] = '\0';
			height = 0;
			lines++;
			continue;
		}

		if (*str == '\0') {
			lines++;
			height = 0;
			continue;
		}

		*str++ = '\r';
	}

	return lines;
}

uint16 GUI_Mentat_Tick(void)
{
	GUI_Mentat_Animation((g_interrogationTimer < g_timerGUI) ? 0 : 1);

	return 0;
}
