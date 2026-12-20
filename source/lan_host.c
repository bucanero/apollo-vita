/*
*   LAN save sharing: host and client
*
*   Host: serves this system's saves to other Apollo apps on the LAN, in the
*   Online DB layout they already read (see ReadOnlineList / ReadOnlineSaves):
*
*     /db/<PLAT>/games.txt              TITLEID=Game name
*     /db/<PLAT>/<TITLEID>/saves.txt    <n>.zip=[folder] Save name (where)
*     /db/<PLAT>/<TITLEID>/<n>.zip      the save, zipped on request
*     /db/<PLAT>/<TITLEID>/icon0.png    the title's icon (ICON0.PNG too)
*
*   PLAT is PSV or PSP (zipped save folder), PS1 (zipped .PSV) or DC (zipped
*   .VMI + .VMS), the same formats as the official Online DB.
*
*   The saves offered are the ones the save lists show: on the system (Vita
*   saves, mounted to zip them; PSP saves in ux0:pspemu; the PS1 Classics'
*   cards; Flycast's VMUs) and on the backup storage (decrypted Vita saves, PSP
*   saves, the cards in PS1/VMC and DC/VMU). A save's card is opened again when
*   it's downloaded; requests that mount saves or open cards run one at a time.
*   Dreamcast saves are grouped by game with DATA/dcsavedb.txt (from the update
*   pack). The host also answers LAN discovery probes (UDP port 8099).
*
*   Client: finds the hosts on the LAN, and points the Online DB menu at the
*   one the user picks (lan_db_url) until they leave it.
*/

#define _GNU_SOURCE     // asprintf(), strndup()
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <ctype.h>
#include <pthread.h>
#include <psp2/net/netctl.h>
#include <mini18n.h>
#include <dbglogger.h>
#include <dbglogger_web.h>

#include "saves.h"
#include "common.h"
#include "settings.h"
#include "types.h"
#include "ps1card.h"
#include "dccard.h"
#include "svpng.h"
#include <lan_discovery.h>
#include "lan_host.h"

#define LAN_HOST_TMP        APOLLO_LOCAL_CACHE "lanhost/"
#define LAN_HOST_WORK       LAN_HOST_TMP "work/"

// Apollo's discovery protocol (dbglogger's lan_discovery.h), set before every
// use: UDP port 8099 (not 987: the PS4 system uses it for Remote Play discovery)
#define APOLLO_DISCOVER_PORT    8099
#define APOLLO_DISCOVER_PROBE   "APOLLO? 1 "
#define APOLLO_DISCOVER_REPLY   "APOLLO! 1 "

static void apollo_discover_setup(void)
{
	lan_disc_setup(APOLLO_DISCOVER_PORT, APOLLO_DISCOVER_PROBE, APOLLO_DISCOVER_REPLY);
}

enum { HOST_PSV, HOST_PSP, HOST_PS1, HOST_DC, HOST_PLAT_COUNT };

static const char* plat_names[HOST_PLAT_COUNT] = { "PSV", "PSP", "PS1", "DC" };

typedef struct
{
	int plat;           // HOST_PSV ...
	char key[24];       // title ID, safe for a URL path
	char* name;         // save name
	char* game;         // DC: the game's name in DATA/dcsavedb.txt, or NULL
	char* title_id;     // the save's own title ID (Vita saves: mount and icon)
	char* dir_name;     // save folder, or PS1/DC save file name
	char* path;         // save folder, or card image
	char* where;        // where it is, for saves.txt
	int slot;           // PS1 slot or DC directory index
	int mount;          // a Vita save on the system: mount it to read it
} host_save_t;

static struct
{
	host_save_t* saves;
	int count, alloc;
	int per_plat[HOST_PLAT_COUNT];

	pthread_mutex_t lock;
	int zip_id;

	volatile int disc_run;
	pthread_t disc_tid;
	char disc_info[LAN_DISC_INFO_LEN];
} host;

char lan_db_url[256];
int lan_connect_request;

/* --- index --------------------------------------------------------------- */

static void make_key(char* out, size_t len, const char* title_id)
{
	size_t i = 0;

	if (!title_id || !title_id[0])
		title_id = "UNKNOWN";

	for (; *title_id && i + 1 < len; title_id++)
		out[i++] = (isalnum((uint8_t)*title_id) || *title_id == '-' || *title_id == '_') ? *title_id : '_';
	out[i] = 0;
}

/*
 * Dreamcast saves have no title ID: a game names its VMU files freely
 * (SONICADV_002, SONICADV_501, ...). DATA/dcsavedb.txt, from the update pack
 * (made from apollo-saves, the same index apollo-dc has built in), maps file
 * names to Saves DB games, so a game's saves are listed together:
 *   PATTERN <TAB> GAME_ID <TAB> Game name
 * most specific first: the first match wins. Read while the index is built.
 */
static char* dc_savedb;

// The Saves DB game of a VMU file: its ID in `id`, and its name (malloc'd)
static int dc_savedb_game(const char* vmu_name, char* id, size_t id_len, char** game)
{
	const char *line, *end, *tab, *tab2;
	char pattern[64];
	size_t len;

	for (line = dc_savedb; line && *line; line = end ? end + 1 : NULL)
	{
		end = strchr(line, '\n');
		len = end ? (size_t)(end - line) : strlen(line);
		if (len && line[len - 1] == '\r')
			len--;

		if (*line == '#' || (tab = memchr(line, '\t', len)) == NULL || (size_t)(tab - line) >= sizeof(pattern) ||
			(tab2 = memchr(tab + 1, '\t', len - (tab + 1 - line))) == NULL)
			continue;

		snprintf(pattern, sizeof(pattern), "%.*s", (int)(tab - line), line);
		if (!wildcard_match_icase(vmu_name, pattern))
			continue;

		snprintf(id, id_len, "%.*s", (int)(tab2 - tab - 1), tab + 1);
		*game = strndup(tab2 + 1, len - (tab2 + 1 - line));
		return 1;
	}

	return 0;
}

static void add_save(int plat, const save_entry_t* item, const char* path, const char* where, int slot, int mount)
{
	host_save_t* s;

	if (host.count == host.alloc)
	{
		int n = host.alloc ? host.alloc * 2 : 64;
		host_save_t* p = realloc(host.saves, n * sizeof(host_save_t));

		if (!p)
			return;
		host.saves = p;
		host.alloc = n;
	}

	s = &host.saves[host.count++];
	memset(s, 0, sizeof(*s));
	s->plat = plat;
	make_key(s->key, sizeof(s->key), item->title_id);
	// a DC save goes with its Saves DB game, if the index knows its file name
	if (plat == HOST_DC && item->dir_name)
	{
		char id[sizeof(s->key)];

		if (dc_savedb_game(item->dir_name, id, sizeof(id), &s->game))
			make_key(s->key, sizeof(s->key), id);
	}
	s->name = strdup(item->name ? item->name : "");
	s->title_id = strdup(item->title_id ? item->title_id : "");
	s->dir_name = strdup(item->dir_name ? item->dir_name : "");
	s->path = strdup(path ? path : "");
	s->where = strdup(where);
	s->slot = slot;
	s->mount = mount;
	host.per_plat[plat]++;

	// save titles can have a line break
	for (char* c = s->name; *c; c++)
		if (*c == '\r' || *c == '\n')
			*c = ' ';
}

// The folder a save folder is in: "ux0:pspemu/PSP/SAVEDATA/ULUS10041DATA/" -> "ux0:pspemu/PSP/SAVEDATA"
static void parent_dir(char* out, size_t len, const char* path)
{
	char* p;

	snprintf(out, len, "%s", path);
	if ((p = strrchr(out, '/')) != NULL && p[1] == 0)
		*p = 0;
	if ((p = strrchr(out, '/')) != NULL)
		*p = 0;
}

// Where a card's saves come from: "<where>: <folder>/<card file>". The file
// name alone repeats (SCEVMC0.VMP in every PS1 Classics save).
static void card_label(char* out, size_t len, const char* where, const char* path)
{
	const char *file = strrchr(path, '/'), *dir = file;

	if (!file)
	{
		snprintf(out, len, "%s: %s", where, path);
		return;
	}

	while (dir > path && dir[-1] != '/')
		dir--;

	snprintf(out, len, "%s: %s", where, (dir > path) ? dir : file + 1);
}

// Adds the saves inside a memory card image (PS1 or DC)
static void index_card(const save_entry_t* card, const char* where)
{
	char label[128];
	list_t* list;
	list_node_t* node;
	save_entry_t* item;
	int dc = (card->flags & SAVE_FLAG_DC) != 0;

	LOG("[LAN host] reading %s card %s", dc ? "DC" : "PS1", card->path);
	if ((list = dc ? ReadVmuList(card->path) : ReadVmcList(card->path)) == NULL)
		return;

	card_label(label, sizeof(label), where, card->path);
	for (node = list_head(list); (item = list_get(node)); node = list_next(node))
	{
		if (dc && item->type == FILE_TYPE_DC)
			add_save(HOST_DC, item, card->path, label, item->blocks, 0);
		else if (!dc && item->type == FILE_TYPE_PS1)
			add_save(HOST_PS1, item, card->path, label, item->blocks, 0);
	}

	UnloadGameList(list);
}

// Adds a save list (the system's or the backup storage's)
static void index_list(list_t* list, const char* where)
{
	char folder[256];
	list_node_t* node;
	save_entry_t* item;

	if (!list)
		return;

	for (node = list_head(list); (item = list_get(node)); node = list_next(node))
	{
		switch (item->type)
		{
		case FILE_TYPE_PSV:
			add_save(HOST_PSV, item, item->path, where, 0, (item->flags & SAVE_FLAG_HDD) != 0);
			break;

		case FILE_TYPE_PSP:
			// a PS1 Classics save folder holds its cards (listed after it as FILE_TYPE_VMC)
			if (item->flags & SAVE_FLAG_PSP)
			{
				parent_dir(folder, sizeof(folder), item->path);
				add_save(HOST_PSP, item, item->path, folder, 0, 0);
			}
			break;

		case FILE_TYPE_VMC:
			if (item->flags & (SAVE_FLAG_PS1 | SAVE_FLAG_DC))
				index_card(item, where);
			break;

		default:
			break;
		}
	}

	UnloadGameList(list);
}

static void free_index(void)
{
	for (int i = 0; i < host.count; i++)
	{
		free(host.saves[i].name);
		free(host.saves[i].game);
		free(host.saves[i].title_id);
		free(host.saves[i].dir_name);
		free(host.saves[i].path);
		free(host.saves[i].where);
	}

	free(host.saves);
	host.saves = NULL;
	host.count = host.alloc = 0;
	memset(host.per_plat, 0, sizeof(host.per_plat));
}

static void build_index(void)
{
	char path[256];

	free_index();
	dc_savedb = readTextFile(APOLLO_DATA_PATH "dcsavedb.txt");

	// the system: Vita saves, ux0:pspemu PSP saves and cards, Flycast's VMUs
	index_list(ReadUserList(USER_PATH_HDD), "System");

	// every backup storage device, as the External Saves menu lists it
	const char* devs[MAX_BACKUP_DEVICES];
	int devcount = get_backup_devices(devs);

	for (int i = 0; i < devcount; i++)
	{
		char where[16];

		snprintf(path, sizeof(path), USB_PATH, devs[i]);
		if (dir_exists(path) != SUCCESS)
			continue;

		snprintf(where, sizeof(where), "%s:", devs[i]);
		index_list(ReadUsbList(path), where);
	}

	free(dc_savedb);
	dc_savedb = NULL;

	LOG("[LAN host] %d saves: PSV %d, PSP %d, PS1 %d, DC %d", host.count,
		host.per_plat[HOST_PSV], host.per_plat[HOST_PSP], host.per_plat[HOST_PS1], host.per_plat[HOST_DC]);
}

/* --- exports ------------------------------------------------------------- */

static void save_entry_of(const host_save_t* s, save_entry_t* e)
{
	memset(e, 0, sizeof(*e));
	e->title_id = s->title_id;
	e->dir_name = s->dir_name;
	e->path = s->path;
	e->type = FILE_TYPE_PSV;
	e->flags = SAVE_FLAG_PSV | SAVE_FLAG_HDD;
}

// A save folder (Vita or PSP) zipped: the zip holds the folder itself
static int zip_folder_save(const host_save_t* s, const char* zip)
{
	save_entry_t e;
	char base[256];
	int ok;

	save_entry_of(s, &e);
	if (s->mount && !vita_SaveMount(&e))
		return 0;

	parent_dir(base, sizeof(base), s->path);
	ok = zip_directory(base, s->path, zip);

	if (s->mount)
		vita_SaveUmount();

	return ok;
}

static int card_open(const host_save_t* s)
{
	return (s->plat == HOST_PS1) ? openMemoryCard(s->path, 0) : dccard_open(s->path);
}

static int zip_card_save(const host_save_t* s, const char* zip)
{
	int ok;

	clean_directory(LAN_HOST_WORK, "");
	if (!card_open(s))
		return 0;

	if (s->plat == HOST_PS1)
		ok = saveSingleSave(LAN_HOST_WORK, s->slot, PS1SAVE_PSV);
	else
		ok = dccard_export_vmi(s->slot, LAN_HOST_WORK);

	// a flat zip of what the export wrote: one .PSV, or a .VMI and its .VMS
	ok = ok && zip_directory(LAN_HOST_TMP "work", LAN_HOST_WORK, zip);
	clean_directory(LAN_HOST_WORK, "");

	return ok;
}

// A card save's icon as a new PNG file in LAN_HOST_TMP. Returns the malloc'd path, or NULL.
static char* export_card_icon(const host_save_t* s)
{
	uint8_t* rgba = NULL;
	char* png = NULL;
	int size = (s->plat == HOST_PS1) ? 16 : 32;
	FILE* fp;

	pthread_mutex_lock(&host.lock);

	if (card_open(s))
		rgba = (s->plat == HOST_PS1) ? getIconRGBA(s->slot, 0) : dccard_get_icon(s->slot);

	if (rgba && asprintf(&png, LAN_HOST_TMP "%d.png", ++host.zip_id) > 0 && (fp = fopen(png, "wb")) != NULL)
	{
		svpng(fp, size, size, rgba, 1);
		fclose(fp);
	}
	else
	{
		free(png);
		png = NULL;
	}

	pthread_mutex_unlock(&host.lock);
	free(rgba);

	return png;
}

// Zips save `s` to a new file in LAN_HOST_TMP. Returns the malloc'd path, or NULL.
static char* export_save(const host_save_t* s)
{
	char* zip;
	int ok;

	pthread_mutex_lock(&host.lock);

	if (asprintf(&zip, LAN_HOST_TMP "%d.zip", ++host.zip_id) < 0)
	{
		pthread_mutex_unlock(&host.lock);
		return NULL;
	}

	ok = (s->plat == HOST_PSV || s->plat == HOST_PSP) ? zip_folder_save(s, zip) : zip_card_save(s, zip);

	pthread_mutex_unlock(&host.lock);

	if (!ok || file_exists(zip) != SUCCESS)
	{
		LOG("[LAN host] error zipping %s save '%s'", plat_names[s->plat], s->dir_name);
		unlink_secure(zip);
		free(zip);
		return NULL;
	}

	return zip;
}

/* --- web ----------------------------------------------------------------- */

static int text_reply(web_response_t* out, char* buf, size_t len, const char* type)
{
	if (!buf)
		buf = strdup("");
	if (!buf)
		return 0;

	out->data = buf;
	out->size = len;
	strncpy(out->type, type, sizeof(out->type) - 1);
	return 1;
}

static int find_plat(const char* name, size_t len)
{
	for (int i = 0; i < HOST_PLAT_COUNT; i++)
		if (strlen(plat_names[i]) == len && strncmp(plat_names[i], name, len) == 0)
			return i;

	return -1;
}

// "/db/" page: what's shared, for a web browser
static int index_page(web_response_t* out)
{
	char* buf = NULL;
	size_t len = 0;

	web_printf(&buf, &len, "<html><head><meta charset=\"UTF-8\"><title>Apollo LAN host</title></head>"
		"<body style=\"font-family: sans-serif\"><h1>Apollo Save Tool - PlayStation Vita</h1>"
		"<p>Set another Apollo app's Online DB URL to this page's address to browse these saves.</p><ul>");

	for (int p = 0; p < HOST_PLAT_COUNT; p++)
		web_printf(&buf, &len, "<li><a href=\"/db/%s/games.txt\">%s</a>: %d saves</li>", plat_names[p], plat_names[p], host.per_plat[p]);

	web_printf(&buf, &len, "</ul></body></html>");
	return text_reply(out, buf, len, ".html");
}

static int games_txt(int plat, web_response_t* out)
{
	char* buf = NULL;
	size_t len = 0;

	for (int i = 0; i < host.count; i++)
	{
		int seen = 0;

		if (host.saves[i].plat != plat)
			continue;

		// one line per title, named after its first save
		for (int j = 0; j < i && !seen; j++)
			seen = (host.saves[j].plat == plat && strcmp(host.saves[j].key, host.saves[i].key) == 0);

		if (!seen)
			web_printf(&buf, &len, "%s=%s\r\n", host.saves[i].key,
				host.saves[i].game ? host.saves[i].game : host.saves[i].name);
	}

	return text_reply(out, buf, len, ".txt");
}

static int saves_txt(int plat, const char* key, web_response_t* out)
{
	char* buf = NULL;
	size_t len = 0;

	for (int i = 0; i < host.count; i++)
	{
		const host_save_t* s = &host.saves[i];

		if (s->plat == plat && strcmp(s->key, key) == 0)
			web_printf(&buf, &len, "%d.zip=[%s] %s (%s)\r\n", i, s->dir_name, s->name, s->where);
	}

	return buf ? text_reply(out, buf, len, ".txt") : 0;
}

// The title's icon, from its first save that has one (the Vita app asks for
// ICON0.PNG for PSP titles, icon0.png for the others)
static int icon_png(int plat, const char* key, web_response_t* out)
{
	for (int i = 0; i < host.count; i++)
	{
		const host_save_t* s = &host.saves[i];

		if (s->plat != plat || strcmp(s->key, key) != 0)
			continue;

		switch (plat)
		{
		case HOST_PS1:
		case HOST_DC:
			if ((out->data = export_card_icon(s)) != NULL)
				return 1;
			continue;

		case HOST_PSP:
			asprintf(&out->data, "%sICON0.PNG", s->path);
			break;

		case HOST_PSV:
			// the game's icon (a save on the backup storage may be for a game not installed)
			asprintf(&out->data, PSV_ICONS_PATH_HDD "/icon0.png", s->title_id);
			if (out->data && file_exists(out->data) != SUCCESS)
			{
				free(out->data);
				asprintf(&out->data, "%ssce_sys/icon0.png", s->path);
			}
			break;
		}

		if (out->data && file_exists(out->data) == SUCCESS)
			return 1;

		free(out->data);
		out->data = NULL;
	}

	return 0;
}

static int lan_host_handler(web_request_t* req, web_response_t* out, void* usr_data)
{
	const char *res = req->resource, *p, *q;
	char key[24], file[32];
	int plat;

	(void) usr_data;

	if (strcmp(res, "/") == 0 || strcmp(res, "/db") == 0 || strcmp(res, "/db/") == 0)
		return index_page(out);

	if (strncmp(res, "/db/", 4) != 0)
		return 0;

	// /db/<PLAT>/...
	p = res + 4;
	if ((q = strchr(p, '/')) == NULL || (plat = find_plat(p, q - p)) < 0)
		return 0;

	p = q + 1;
	if (strcmp(p, "games.txt") == 0)
		return games_txt(plat, out);

	// <TITLEID>/<file>
	if ((q = strchr(p, '/')) == NULL || (size_t)(q - p) >= sizeof(key) || strchr(q + 1, '/'))
		return 0;

	snprintf(key, sizeof(key), "%.*s", (int)(q - p), p);
	snprintf(file, sizeof(file), "%s", q + 1);

	if (strcmp(file, "saves.txt") == 0)
		return saves_txt(plat, key, out);

	if (strcasecmp(file, "icon0.png") == 0)
		return icon_png(plat, key, out);

	// <n>.zip
	{
		char* end;
		long n = strtol(file, &end, 10);

		if (end == file || strcmp(end, ".zip") != 0 || n < 0 || n >= host.count ||
			host.saves[n].plat != plat || strcmp(host.saves[n].key, key) != 0)
			return 0;

		LOG("[LAN host] sending %s save '%s'", plat_names[plat], host.saves[n].dir_name);
		out->data = export_save(&host.saves[n]);
		return (out->data != NULL);
	}
}

/* --- discovery ----------------------------------------------------------- */

static void* discovery_thread(void* arg)
{
	int fd = lan_disc_responder_open();

	(void) arg;
	if (fd < 0)
	{
		LOG("[LAN host] discovery: can't bind UDP port %d", lan_disc_port());
		return NULL;
	}

	LOG("[LAN host] discovery: answering on UDP port %d", lan_disc_port());
	while (host.disc_run)
		if (lan_disc_responder_poll(fd, host.disc_info, 250) > 0)
			LOG("[LAN host] discovery: answered a probe");

	lan_disc_responder_close(fd);
	return NULL;
}

// What discovery replies say about this host. name= goes last (it may have
// spaces), and only when there is one.
static void make_disc_info(const char* sys_name)
{
	char offers[32] = "";
	size_t n;

	for (int p = 0; p < HOST_PLAT_COUNT; p++)
	{
		if (!host.per_plat[p])
			continue;
		if (offers[0])
			strcat(offers, ",");
		strcat(offers, plat_names[p]);
	}

	n = snprintf(host.disc_info, sizeof(host.disc_info), "plat=PSV port=%d db=/db/ app=" APOLLO_VERSION " offers=%s",
		LAN_HOST_PORT, offers[0] ? offers : "-");

	if (sys_name && sys_name[0] && n < sizeof(host.disc_info))
		snprintf(host.disc_info + n, sizeof(host.disc_info) - n, " name=%s", sys_name);
}

/* --- host start / stop --------------------------------------------------- */

int lan_host_start(const char* sys_name)
{
	mkdirs(LAN_HOST_WORK);
	clean_directory(LAN_HOST_WORK, "");
	clean_directory(LAN_HOST_TMP, ".zip");
	clean_directory(LAN_HOST_TMP, ".png");

	build_index();

	pthread_mutex_init(&host.lock, NULL);
	host.zip_id = 0;

	if (!web_server_start(LAN_HOST_PORT, lan_host_handler, NULL))
	{
		pthread_mutex_destroy(&host.lock);
		free_index();
		return 0;
	}

	make_disc_info(sys_name);
	apollo_discover_setup();
	host.disc_run = 1;
	if (pthread_create(&host.disc_tid, NULL, discovery_thread, NULL) != 0)
	{
		LOG("[LAN host] discovery thread not started: manual IP only");
		host.disc_run = 0;
	}

	return 1;
}

void lan_host_stop(void)
{
	if (host.disc_run)
	{
		host.disc_run = 0;
		pthread_join(host.disc_tid, NULL);
	}

	web_server_stop();
	pthread_mutex_destroy(&host.lock);

	clean_directory(LAN_HOST_WORK, "");
	clean_directory(LAN_HOST_TMP, ".zip");
	clean_directory(LAN_HOST_TMP, ".png");
	free_index();
}

int lan_host_count(int* psv, int* psp, int* ps1, int* dc)
{
	if (psv) *psv = host.per_plat[HOST_PSV];
	if (psp) *psp = host.per_plat[HOST_PSP];
	if (ps1) *ps1 = host.per_plat[HOST_PS1];
	if (dc)  *dc  = host.per_plat[HOST_DC];

	return host.count;
}

/* --- client -------------------------------------------------------------- */

int lan_find_hosts(const char* sys_name, lan_disc_host_t* hosts, int max_hosts)
{
	SceNetCtlInfo ip, mask;
	char info[LAN_DISC_INFO_LEN];
	size_t n;

	memset(&ip, 0, sizeof(ip));
	memset(&mask, 0, sizeof(mask));
	if (sceNetCtlInetGetInfo(SCE_NETCTL_INFO_GET_IP_ADDRESS, &ip) < 0 || !ip.ip_address[0])
		return -1;
	sceNetCtlInetGetInfo(SCE_NETCTL_INFO_GET_NETMASK, &mask);

	n = snprintf(info, sizeof(info), "plat=PSV app=" APOLLO_VERSION " wants=PSV,PSP,PS1,DC");
	if (sys_name && sys_name[0] && n < sizeof(info))
		snprintf(info + n, sizeof(info) - n, " name=%s", sys_name);

	LOG("[LAN client] searching from %s/%s", ip.ip_address, mask.netmask);
	apollo_discover_setup();
	return lan_disc_search(info, ip.ip_address, mask.netmask[0] ? mask.netmask : NULL, 3000, 1000, hosts, max_hosts);
}

int lan_host_url(const lan_disc_host_t* h, char* url, size_t len)
{
	char port[8] = "8080", db[64] = "/db/";

	lan_disc_get_field(h->info, "port", port, sizeof(port));
	lan_disc_get_field(h->info, "db", db, sizeof(db));

	return snprintf(url, len, "http://%s:%s%s%s", h->ip, port, (db[0] == '/') ? "" : "/", db) < (int) len;
}

int lan_local_ip(char* ip, size_t len)
{
	SceNetCtlInfo info;

	memset(&info, 0, sizeof(info));
	if (sceNetCtlInetGetInfo(SCE_NETCTL_INFO_GET_IP_ADDRESS, &info) < 0 || !info.ip_address[0])
		return 0;

	snprintf(ip, len, "%s", info.ip_address);
	return 1;
}

int lan_host_url_ip(const char* ip, char* url, size_t len)
{
	unsigned int a, b, c, d;
	char extra;

	// four numbers, nothing after them but spaces
	if (sscanf(ip, "%u.%u.%u.%u %c", &a, &b, &c, &d, &extra) != 4 || a > 255 || b > 255 || c > 255 || d > 255)
		return 0;

	return snprintf(url, len, "http://%u.%u.%u.%u:%d/db/", a, b, c, d, LAN_HOST_PORT) < (int) len;
}
