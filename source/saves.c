#include <stdio.h>
#include <string.h>
#include <assert.h>
#include <unistd.h>
#include <time.h>
#include <dirent.h>
#include <psp2/appmgr.h>
#include <libxml/parser.h>
#include <mini18n.h>

#include "saves.h"
#include "common.h"
#include "sfo.h"
#include "settings.h"
#include "utils.h"
#include "sqlite3.h"
#include "vitashell_user.h"
#include "ps1card.h"
#include "dccard.h"
#include "dcsave.h"

#define UTF8_CHAR_STAR		"\xE2\x98\x85"

#define CHAR_ICON_VMC		"\x02"
#define CHAR_ICON_NET		"\x09"
#define CHAR_ICON_ZIP		"\x0C"
#define CHAR_ICON_COPY		"\x0B"
#define CHAR_ICON_SIGN		"\x06"
#define CHAR_ICON_USER		"\x07"
#define CHAR_ICON_LOCK		"\x08"
#define CHAR_ICON_WARN		"\x0F"

#define MAX_MOUNT_POINT_LENGTH 16

int sqlite_init(void);

static char pfs_mount_point[MAX_MOUNT_POINT_LENGTH];
static const int known_pfs_ids[] = { 0x6E, 0x12E, 0x12F, 0x3ED };

static sqlite3* open_sqlite_db(const char* db_path)
{
	sqlite3 *db;

	// initialize the SceSqlite rw_vfs
	if (sqlite_init() != SQLITE_OK)
	{
		LOG("Error sqlite init");
		return NULL;
	}

	LOG("Opening '%s'...", db_path);
	if (sqlite3_open_v2(db_path, &db, SQLITE_OPEN_READONLY, NULL) != SQLITE_OK)
	{
		LOG("Error db open: %s", sqlite3_errmsg(db));
		return NULL;
	}

	return db;
}

static int get_name_fallback(const char* titleid, char* name)
{
	FILE* fp;
	int ret = 0;
	char path[256];

	snprintf(path, sizeof(path), APOLLO_DATA_PATH "%s", "psvtitleid.txt");
	fp = fopen(path, "r");
	if (!fp)
		return 0;

	while(!ret && fgets(path, sizeof(path), fp))
	{
		if (strncmp(path, titleid, 9) != 0)
			continue;

		path[strlen(path)-1] = 0;
		strncpy(name, path+10, 0x80);
		ret = 1;
	}
	fclose(fp);

	return ret;
}

static int get_appdb_title(sqlite3* db, const char* titleid, char* name)
{
	sqlite3_stmt* res;

	if (!db)
		return 0;

	char* query = sqlite3_mprintf("SELECT titleId, title FROM tbl_appinfo_icon WHERE (titleId = %Q)", titleid);

	if (sqlite3_prepare_v2(db, query, -1, &res, NULL) != SQLITE_OK || sqlite3_step(res) != SQLITE_ROW)
	{
		LOG("Failed to fetch data: %s", sqlite3_errmsg(db));
		sqlite3_free(query);
		return get_name_fallback(titleid, name);
	}

	strncpy(name, (const char*) sqlite3_column_text(res, 1), 0x80);
	sqlite3_free(query);

	query = strchr(name, '\n');
	if (query)
		*query = ' ';

	return 1;
}

int get_name_title_id(const char* titleid, char* name)
{
	int ret;
	sqlite3* appdb = open_sqlite_db(USER_PATH_HDD);

	ret = get_appdb_title(appdb, titleid, name);
	sqlite3_close(appdb);

	return ret;
}

int vita_SaveUmount(void)
{
	if (pfs_mount_point[0] == 0)
		return 0;

	int umountErrorCode = sceAppMgrUmount(pfs_mount_point);
	if (umountErrorCode < 0)
	{
		LOG("UMOUNT_ERROR (%X)", umountErrorCode);
		notification(_("Warning! Save couldn't be unmounted!"));
		return 0;
	}
	pfs_mount_point[0] = 0;

	return (umountErrorCode == SUCCESS);
}

int vita_SaveMount(const save_entry_t *save)
{
	char klicensee[0x10];
	ShellMountIdArgs args;

	memset(klicensee, 0, sizeof(klicensee));

	args.process_titleid = "NP0APOLLO";
	args.path = save->path;
	args.desired_mount_point = NULL;
	args.klicensee = klicensee;
	args.mount_point = pfs_mount_point;

	for (int i = 0; i < countof(known_pfs_ids); i++)
	{
		args.id = known_pfs_ids[i];
		if (shellUserMountById(&args) < 0)
			continue;

		LOG("[%s] '%s' mounted (%s)", save->title_id, pfs_mount_point, save->path);
		return 1;
	}

	int mountErrorCode = sceAppMgrGameDataMount(save->path, 0, 0, pfs_mount_point);
	if (mountErrorCode < 0)
	{
		LOG("ERROR (%X): can't mount '%s/%s'", mountErrorCode, save->title_id, save->dir_name);
		return 0;
	}

	LOG("[%s] '/%s' mounted (%s)", save->title_id, pfs_mount_point, save->path);
	return 1;
}

int orbis_UpdateSaveParams(const char* mountPath, const char* title, const char* subtitle, const char* details)
{
	/*
	OrbisSaveDataParam saveParams;
	OrbisSaveDataMountPoint mount;

	memset(&saveParams, 0, sizeof(OrbisSaveDataParam));
	memset(&mount, 0, sizeof(OrbisSaveDataMountPoint));

	strncpy(mount.data, mountPath, sizeof(mount.data));
	strncpy(saveParams.title, title, ORBIS_SAVE_DATA_TITLE_MAXSIZE);
	strncpy(saveParams.subtitle, subtitle, ORBIS_SAVE_DATA_SUBTITLE_MAXSIZE);
	strncpy(saveParams.details, details, ORBIS_SAVE_DATA_DETAIL_MAXSIZE);
	saveParams.mtime = time(NULL);

	int32_t setParamResult = sceSaveDataSetParam(&mount, ORBIS_SAVE_DATA_PARAM_TYPE_ALL, &saveParams, sizeof(OrbisSaveDataParam));
	if (setParamResult < 0) {
		LOG("sceSaveDataSetParam error (%X)", setParamResult);
		return 0;
	}

	return (setParamResult == SUCCESS);
*/ return 0;
}

/*
 * Function:		endsWith()
 * File:			saves.c
 * Project:			Apollo PS3
 * Description:		Checks to see if a ends with b
 * Arguments:
 *	a:				String
 *	b:				Potential end
 * Return:			pointer if true, NULL if false
 */
static char* endsWith(const char * a, const char * b)
{
	int al = strlen(a), bl = strlen(b);
    
	if (al < bl)
		return NULL;

	a += (al - bl);
	while (*a)
		if (toupper(*a++) != toupper(*b++)) return NULL;

	return (char*) (a - bl);
}

/*
 * Function:		readFile()
 * File:			saves.c
 * Project:			Apollo PS3
 * Description:		reads the contents of a file into a new buffer
 * Arguments:
 *	path:			Path to file
 * Return:			Pointer to the newly allocated buffer
 */
char * readTextFile(const char * path)
{
	FILE *f = fopen(path, "rb");

	if (!f)
		return NULL;

	fseek(f, 0, SEEK_END);
	long fsize = ftell(f);
	fseek(f, 0, SEEK_SET);
	if (fsize <= 0)
	{
		fclose(f);
		return NULL;
	}

	char * string = malloc(fsize + 1);
	fread(string, fsize, 1, f);
	fclose(f);

	string[fsize] = 0;

	return string;
}

static code_entry_t* _createCmdCode(uint8_t type, const char* icon, const char* name, char code)
{
	code_entry_t* entry = (code_entry_t *)calloc(1, sizeof(code_entry_t));
	entry->type = type;
	asprintf(&entry->codes, "%c", code);
	if (name)
		asprintf(&entry->name, "%s%s", (icon ? icon : ""), name);

	return entry;
}

static option_entry_t* _initOptions(int count)
{
	option_entry_t* options = (option_entry_t*)calloc(count, sizeof(option_entry_t));

	for(int i = 0; i < count; i++)
	{
		options[i].sel = -1;
		options[i].opts = list_alloc();
	}

	return options;
}

static void _createOptions(code_entry_t* code, const char* name, char value)
{
	option_value_t* optval;
	code->options_count = 1;
	code->options = _initOptions(1);

	optval = malloc(sizeof(option_value_t));
	asprintf(&optval->name, "%s (%s)", name, UX0_PATH);
	asprintf(&optval->value, "%c%c", value, STORAGE_UX0);
	list_append(code->options[0].opts, optval);

	optval = malloc(sizeof(option_value_t));
	asprintf(&optval->name, "%s (%s)", name, UMA0_PATH);
	asprintf(&optval->value, "%c%c", value, STORAGE_UMA0);
	list_append(code->options[0].opts, optval);

	if (dir_exists(IMC0_PATH) == SUCCESS)
	{
		optval = malloc(sizeof(option_value_t));
		asprintf(&optval->name, "%s (%s)", name, IMC0_PATH);
		asprintf(&optval->value, "%c%c", value, STORAGE_IMC0);
		list_append(code->options[0].opts, optval);
	}

	if (dir_exists(XMC0_PATH) == SUCCESS)
	{
		optval = malloc(sizeof(option_value_t));
		asprintf(&optval->name, "%s (%s)", name, XMC0_PATH);
		asprintf(&optval->value, "%c%c", value, STORAGE_XMC0);
		list_append(code->options[0].opts, optval);
	}

	return;
}

static save_entry_t* _createSaveEntry(uint16_t flag, const char* icon, const char* name)
{
	save_entry_t* entry = (save_entry_t *)calloc(1, sizeof(save_entry_t));
	entry->flags = flag;
	asprintf(&entry->name, "%s%s", (icon ? icon : ""), name);

	return entry;
}

/*
 * The backup storage devices that are there ("ux0", "uma0"...): ux0 always,
 * uma0, imc0 and xmc0 when their data/ folder is found. Returns how many.
 */
int get_backup_devices(const char* devs[MAX_BACKUP_DEVICES])
{
	static const char* const known[MAX_BACKUP_DEVICES] = {"ux0", "uma0", "imc0", "xmc0"};
	char path[32];
	int count = 0;

	for (int i = 0; i < MAX_BACKUP_DEVICES; i++)
	{
		snprintf(path, sizeof(path), "%s:data/", known[i]);
		if (i && dir_exists(path) != SUCCESS)
			continue;

		devs[count++] = known[i];
	}

	return count;
}

static void _walk_dir_list(const char* startdir, const char* inputdir, const char* mask, list_t* list)
{
	char fullname[256];
	struct dirent *dirp;
	int len = strlen(startdir);
	DIR *dp = opendir(inputdir);

	if (!dp) {
		LOG("Failed to open input directory: '%s'", inputdir);
		return;
	}

	while ((dirp = readdir(dp)) != NULL)
	{
		if ((strcmp(dirp->d_name, ".")  == 0) || (strcmp(dirp->d_name, "..") == 0) || (strcmp(dirp->d_name, "sce_sys") == 0) ||
			(strcmp(dirp->d_name, "ICON0.PNG") == 0) || (strcmp(dirp->d_name, "PARAM.SFO") == 0) || (strcmp(dirp->d_name,"PIC1.PNG") == 0) ||
			(strcmp(dirp->d_name, "ICON1.PMF") == 0) || (strcmp(dirp->d_name, "SND0.AT3") == 0))
			continue;

		snprintf(fullname, sizeof(fullname), "%s%s", inputdir, dirp->d_name);

		if (dirp->d_stat.st_mode & SCE_S_IFDIR)
		{
			strcat(fullname, "/");
			_walk_dir_list(startdir, fullname, mask, list);
		}
		else if (wildcard_match_icase(dirp->d_name, mask))
		{
			//LOG("Adding file '%s'", fullname+len);
			list_append(list, strdup(fullname+len));
		}
	}
	closedir(dp);
}

static option_entry_t* _getFileOptions(const char* save_path, const char* mask, uint8_t is_cmd)
{
	char *filename;
	list_t* file_list;
	list_node_t* node;
	option_value_t* optval;
	option_entry_t* opt;

	LOG("Loading filenames {%s} from '%s'...", mask, save_path);

	file_list = list_alloc();
	_walk_dir_list(save_path, save_path, mask, file_list);

	if (!list_count(file_list))
	{
		is_cmd = 0;
		asprintf(&filename, CHAR_ICON_WARN " --- %s%s --- " CHAR_ICON_WARN, save_path, mask);
		list_append(file_list, filename);
	}

	opt = _initOptions(1);

	for (node = list_head(file_list); (filename = list_get(node)); node = list_next(node))
	{
		LOG("Adding '%s' (%s)", filename, mask);

		optval = malloc(sizeof(option_value_t));
		optval->name = filename;

		if (is_cmd)
			asprintf(&optval->value, "%c", is_cmd);
		else
			asprintf(&optval->value, "%s", mask);

		list_append(opt[0].opts, optval);
	}

	list_free(file_list);

	return opt;
}

static void _addBackupCommands(save_entry_t* item)
{
	code_entry_t* cmd;
	option_value_t* optval;

	cmd = _createCmdCode(PATCH_COMMAND, CHAR_ICON_SIGN " ", _("Apply Changes & Resign"), CMD_RESIGN_SAVE);
	list_append(item->codes, cmd);

	cmd = _createCmdCode(PATCH_COMMAND, CHAR_ICON_USER " ", _("View Save Details"), CMD_VIEW_DETAILS);
	list_append(item->codes, cmd);

	cmd = _createCmdCode(PATCH_NULL, NULL, NULL, CMD_CODE_NULL);
	asprintf(&cmd->name, "----- " UTF8_CHAR_STAR " %s " UTF8_CHAR_STAR " -----", _("File Backup"));
	list_append(item->codes, cmd);

	cmd = _createCmdCode(PATCH_COMMAND, CHAR_ICON_COPY " ", _("Copy save game"), CMD_CODE_NULL);
	_createOptions(cmd, _("Copy Save to Backup Storage"), CMD_COPY_SAVE_USB);
	if (!(item->flags & SAVE_FLAG_HDD))
	{
		optval = malloc(sizeof(option_value_t));
		asprintf(&optval->name, "%s (ux0:%s/)", _("Copy Save to User Storage"), (item->flags & SAVE_FLAG_PSP) ? "pspemu":"user");
		asprintf(&optval->value, "%c", CMD_COPY_SAVE_HDD);
		list_append(cmd->options[0].opts, optval);
	}
	list_append(item->codes, cmd);

	if (apollo_config.ftp_url[0] && item->flags & (SAVE_FLAG_HDD|SAVE_FLAG_PSP))
	{
		cmd = _createCmdCode(PATCH_COMMAND, CHAR_ICON_NET " ", _("Upload save backup to FTP"), CMD_UPLOAD_SAVE);
		list_append(item->codes, cmd);
	}

	cmd = _createCmdCode(PATCH_COMMAND, CHAR_ICON_ZIP " ", _("Export save game to Zip"), CMD_CODE_NULL);
	_createOptions(cmd, _("Export Zip to Backup Storage"), CMD_EXPORT_ZIP_USB);
	list_append(item->codes, cmd);

	cmd = _createCmdCode(PATCH_COMMAND, CHAR_ICON_COPY " ", _("Export decrypted save files"), CMD_CODE_NULL);
	cmd->options_count = 1;
	cmd->options = _getFileOptions(item->path, "*", CMD_DECRYPT_FILE);
	list_append(item->codes, cmd);

	cmd = _createCmdCode(PATCH_COMMAND, CHAR_ICON_COPY " ", _("Import decrypted save files"), CMD_CODE_NULL);
	cmd->options_count = 1;
	cmd->options = _getFileOptions(item->path, "*", CMD_IMPORT_DATA_FILE);
	list_append(item->codes, cmd);

	cmd = _createCmdCode(PATCH_COMMAND, CHAR_ICON_SIGN " ", _("Hex Edit save game files"), CMD_CODE_NULL);
	cmd->options_count = 1;
	cmd->options = _getFileOptions(item->path, "*", CMD_HEX_EDIT_FILE);
	list_append(item->codes, cmd);
}

static option_entry_t* _getSaveTitleIDs(const char* title_id)
{
	option_value_t* optval;
	option_entry_t* opt;
	char tmp[16];
	const char *ptr;
	const char *tid = NULL;//get_game_title_ids(title_id);

	if (!tid)
		tid = title_id;

	LOG("Adding TitleIDs=%s", tid);
	opt = _initOptions(1);

	ptr = tid;
	while (*ptr++)
	{
		if ((*ptr == '/') || (*ptr == 0))
		{
			memset(tmp, 0, sizeof(tmp));
			strncpy(tmp, tid, ptr - tid);
			optval = malloc(sizeof(option_value_t));
			asprintf(&optval->name, "%s", tmp);
			asprintf(&optval->value, "%c", SFO_CHANGE_TITLE_ID);
			list_append(opt[0].opts, optval);
			tid = ptr+1;
		}
	}

	return opt;
}

static void addVitaCommands(save_entry_t* save)
{
	code_entry_t* cmd;

	cmd = _createCmdCode(PATCH_NULL, NULL, NULL, CMD_CODE_NULL);
	asprintf(&cmd->name, "----- " UTF8_CHAR_STAR " %s " UTF8_CHAR_STAR " -----", _("Keystone Backup"));
	list_append(save->codes, cmd);

	cmd = _createCmdCode(PATCH_COMMAND, CHAR_ICON_LOCK " ", _("Export Keystone"), CMD_EXP_KEYSTONE);
	list_append(save->codes, cmd);

	cmd = _createCmdCode(PATCH_COMMAND, CHAR_ICON_LOCK " ", _("Import Keystone"), CMD_IMP_KEYSTONE);
	list_append(save->codes, cmd);

	cmd = _createCmdCode(PATCH_COMMAND, CHAR_ICON_LOCK " ", _("Dump save Fingerprint"), CMD_EXP_FINGERPRINT);
	list_append(save->codes, cmd);

	return;
}

static void add_vmp_commands(save_entry_t* save)
{
	char path[256];
	code_entry_t* cmd;

	cmd = _createCmdCode(PATCH_NULL, NULL, NULL, CMD_CODE_NULL);
	asprintf(&cmd->name, "----- " UTF8_CHAR_STAR " %s " UTF8_CHAR_STAR " -----", _("Virtual Memory Card"));
	list_append(save->codes, cmd);

	if (endsWith(save->path, ".VMP"))
	{
		cmd = _createCmdCode(PATCH_COMMAND, CHAR_ICON_SIGN " ", _("Resign Memory Card"), CMD_RESIGN_VMP);
		list_append(save->codes, cmd);
	}

	cmd = _createCmdCode(PATCH_COMMAND, CHAR_ICON_COPY " ", _("Export Memory Card to .MCR"), CMD_EXP_VMP2MCR);
	list_append(save->codes, cmd);

	snprintf(path, sizeof(path), _("Import .MCR files to %s"), strrchr(save->path, '/')+1);
	cmd = _createCmdCode(PATCH_COMMAND, CHAR_ICON_COPY " ", path, CMD_CODE_NULL);
	cmd->options_count = 1;
	snprintf(path, sizeof(path), PS1_SAVES_PATH_HDD "%s/", save->title_id);
	cmd->options = _getFileOptions(path, "*.MCR", CMD_IMP_MCR2VMP);
	list_append(save->codes, cmd);

	return;
}

static void add_psp_commands(save_entry_t* item)
{
	code_entry_t* cmd;

	cmd = _createCmdCode(PATCH_COMMAND, CHAR_ICON_WARN " ", _("Delete Save Game"), CMD_DELETE_SAVE);
	list_append(item->codes, cmd);

	cmd = _createCmdCode(PATCH_NULL, NULL, NULL, CMD_CODE_NULL);
	asprintf(&cmd->name, "----- " UTF8_CHAR_STAR " %s " UTF8_CHAR_STAR " -----", _("Game Key Backup"));
	list_append(item->codes, cmd);

	cmd = _createCmdCode(PATCH_COMMAND, CHAR_ICON_LOCK " ", _("Dump binary Save-game Key"), CMD_EXP_PSPKEY);
	list_append(item->codes, cmd);

	cmd = _createCmdCode(PATCH_COMMAND, CHAR_ICON_LOCK " ", _("Export Save-game Key (text file)"), CMD_DUMP_PSPKEY);
	list_append(item->codes, cmd);

	return;
}

option_entry_t* get_file_entries(const char* path, const char* mask)
{
	return _getFileOptions(path, mask, CMD_CODE_NULL);
}

/*
 * VMC saves live inside the open memory card image, not as files on disk.
 * PS1 and DC saves are a single data file (the save itself, named after it).
 */
int vmc_read_save_file(const save_entry_t* save, const char* filename, uint8_t** data, size_t* size)
{
	uint32_t len;

	switch (save->type)
	{
	case FILE_TYPE_PS1:
		// Save data without the 128-byte directory header
		*data = getSaveBytes(save->blocks, &len);
		*size = len - PS1CARD_HEADER_SIZE;
		memmove(*data, *data + PS1CARD_HEADER_SIZE, *size);
		return 1;

	case FILE_TYPE_DC:
		return dccard_read_file(save->blocks, data, size);
	}

	return 0;
}

int vmc_write_save_file(const save_entry_t* save, const char* filename, const uint8_t* data, size_t size)
{
	switch (save->type)
	{
	case FILE_TYPE_PS1:
		return setRawSaveBytes(save->blocks, data, size);

	case FILE_TYPE_DC:
		return dccard_write_file(save->blocks, data, size);
	}

	return 0;
}

// PS1 and DC saves have a single data file: the save name stored on the memory card
static option_entry_t* _getVmcFileOptions(const char* save_name, const char* mask, uint8_t is_cmd)
{
	option_value_t* optval;
	option_entry_t* opt = _initOptions(1);

	optval = malloc(sizeof(option_value_t));
	optval->name = strdup(save_name);

	if (is_cmd)
		asprintf(&optval->value, "%c", is_cmd);
	else
		asprintf(&optval->value, "%s", mask);

	list_append(opt[0].opts, optval);

	return opt;
}

static option_entry_t* get_vmc_file_entries(const char* save_name, const char* mask)
{
	return _getVmcFileOptions(save_name, mask, CMD_CODE_NULL);
}

static void _addVmcHexEditCommand(save_entry_t* save)
{
	code_entry_t* cmd;

	cmd = _createCmdCode(PATCH_COMMAND, CHAR_ICON_SIGN " ", _("Hex Edit save game files"), CMD_CODE_NULL);
	cmd->options_count = 1;
	cmd->options = _getVmcFileOptions(save->dir_name, "*", CMD_HEX_EDIT_FILE);
	list_append(save->codes, cmd);
}

// Whether a code's ":file" target applies to this save. PS1 and DC targets
// name the save itself.
static int _vmc_code_matches(const save_entry_t* save, const char* target)
{
	if (!target || !target[0] || target[0] == '~')
		return 1;

	return wildcard_match_icase(save->dir_name, strrchr(target, '\\') ? strrchr(target, '\\')+1 : target);
}

static void _addVmcCheatCodes(save_entry_t* save)
{
	code_entry_t* cmd;
	list_node_t* node;
	char filePath[256];
	char* buffer;

	snprintf(filePath, sizeof(filePath), APOLLO_DATA_PATH "%s.savepatch", save->title_id);
	if ((buffer = readTextFile(filePath)) == NULL)
		return;

	cmd = _createCmdCode(PATCH_NULL, NULL, NULL, CMD_CODE_NULL);
	asprintf(&cmd->name, "----- " UTF8_CHAR_STAR " %s " UTF8_CHAR_STAR " -----", _("Cheats"));
	list_append(save->codes, cmd);

	cmd = _createCmdCode(PATCH_COMMAND, CHAR_ICON_USER " ", _("View Raw Patch File"), CMD_VIEW_RAW_PATCH);
	list_append(save->codes, cmd);

	node = list_tail(save->codes);
	LOG("Loading BSD codes '%s'...", filePath);
	apollo_load_code_list(buffer, save->codes, &get_vmc_file_entries, save->dir_name);
	free(buffer);

	// A patch can cover several saves of a game (e.g. a system file and the
	// slot files): disable the codes that target a different file
	for (node = list_next(node); (cmd = list_get(node)); node = list_next(node))
		if (!_vmc_code_matches(save, cmd->file))
		{
			// [DEFAULT:...] codes load activated: PS1 and DC apply every code to
			// the save itself, so a rejected one must not stay active
			LOG("(%s) Disabled code '%s'", cmd->file, cmd->name);
			cmd->flags |= (APOLLO_CODE_FLAG_ALERT | APOLLO_CODE_FLAG_DISABLED);
			cmd->activated = 0;
		}
}

/*
 * DC saves have no title ID: games name their VMU files freely (SONICADV_002,
 * SONICADV_501, ...) and per region. DATA/dctitleid.txt, generated from the
 * patches' "; DC:" header lines, maps file name patterns to a patch:
 *   PATTERN <TAB> PATCH_ID <TAB> TITLE
 * sorted most specific first, so the first match wins. Returns the patch ID,
 * or NULL to fall back to a patch named after the file itself.
 */
static char* get_dc_patch_id(const char* catalog, const char* vmu_name)
{
	const char *line, *end, *tab;
	char pattern[64];
	size_t len;

	for (line = catalog; line && *line; line = end ? end + 1 : NULL)
	{
		end = strchr(line, '\n');
		len = end ? (size_t)(end - line) : strlen(line);

		if (*line == '#' || (tab = memchr(line, '\t', len)) == NULL || (size_t)(tab - line) >= sizeof(pattern))
			continue;

		snprintf(pattern, sizeof(pattern), "%.*s", (int)(tab - line), line);
		if (!wildcard_match_icase(vmu_name, pattern))
			continue;

		len -= (tab + 1 - line);
		line = tab + 1;
		if ((tab = memchr(line, '\t', len)) != NULL)
			len = tab - line;

		while (len && (line[len-1] == '\r' || line[len-1] == ' '))
			len--;

		return len ? strndup(line, len) : NULL;
	}

	return NULL;
}

/*
 * Function:		ReadLocalCodes()
 * File:			saves.c
 * Project:			Apollo PS3
 * Description:		Reads an entire NCL file into an array of code_entry
 * Arguments:
 *	path:			Path to ncl
 *	_count_count:	Pointer to int (set to the number of codes within the ncl)
 * Return:			Returns an array of code_entry, null if failed to load
 */
int ReadCodes(save_entry_t * save)
{
	list_node_t* node;
	code_entry_t * code;
	char filePath[256];
	char * buffer = NULL;

	save->codes = list_alloc();

	if (save->flags & SAVE_FLAG_PSV && save->flags & SAVE_FLAG_HDD && !vita_SaveMount(save))
	{
		code = _createCmdCode(PATCH_NULL, NULL, NULL, CMD_CODE_NULL);
		asprintf(&code->name, CHAR_ICON_WARN " --- %s --- " CHAR_ICON_WARN, _("Error Mounting Save!"));
		list_append(save->codes, code);
		return list_count(save->codes);
	}

	_addBackupCommands(save);

	if (save->flags & SAVE_FLAG_PSP)
		add_psp_commands(save);
	else
		addVitaCommands(save);

	// PS1 Classic folder (CONFIG.BIN + SCEVMC*.VMP): the PS1 patch codes target
	// save files inside the memory card, so they're only offered on the
	// "(MemCard)" entries
	if (save->flags & SAVE_FLAG_PS1)
		goto skip_end;

	snprintf(filePath, sizeof(filePath), APOLLO_DATA_PATH "%s.savepatch", save->title_id);
	if ((buffer = readTextFile(filePath)) == NULL)
		goto skip_end;

	code = _createCmdCode(PATCH_NULL, NULL, NULL, CMD_CODE_NULL);
	asprintf(&code->name, "----- " UTF8_CHAR_STAR " %s " UTF8_CHAR_STAR " -----", _("Cheats"));
	list_append(save->codes, code);

	code = _createCmdCode(PATCH_COMMAND, CHAR_ICON_USER " ", _("View Raw Patch File"), CMD_VIEW_RAW_PATCH);
	list_append(save->codes, code);

	node = list_tail(save->codes);
	LOG("Loading BSD codes '%s'...", filePath);
	apollo_load_code_list(buffer, save->codes, &get_file_entries, save->path);
	free (buffer);

	for (node = list_next(node); (code = list_get(node)); node = list_next(node))
		if (strchr(code->file, '\\') != NULL && code->file[0] != '~')
		{
			buffer = strdup(code->file);
			strchr(buffer, '\\')[0] = 0;
			if(!wildcard_match_icase(save->dir_name, buffer))
			{
				LOG("(%s) Disabled code '%s'", buffer, code->name);
				code->flags |= (APOLLO_CODE_FLAG_ALERT | APOLLO_CODE_FLAG_DISABLED);
			}
			free(buffer);
		}

skip_end:
	if (save->flags & SAVE_FLAG_PSV && save->flags & SAVE_FLAG_HDD)
		vita_SaveUmount();

	LOG("Loaded %ld codes", list_count(save->codes));

	return list_count(save->codes);
}

static char* _get_xml_node_value(xmlNode * a_node, const xmlChar* node_name)
{
	xmlNode *cur_node = NULL;
	char *value = NULL;

	for (cur_node = a_node; cur_node && !value; cur_node = cur_node->next)
	{
		if (cur_node->type != XML_ELEMENT_NODE)
			continue;

		if (xmlStrcasecmp(cur_node->name, node_name) == 0)
		{
			value = (char*) xmlNodeGetContent(cur_node);
//			LOG("xml value=%s", value);
		}
	}

	return value;
}

static int get_usb_trophies(save_entry_t* item)
{
	DIR *d;
	struct dirent *dir;
	code_entry_t * cmd;
	char filePath[256];
	xmlDoc *doc = NULL;
	xmlNode *root_element = NULL;
	char *name, *commid;

	d = opendir(item->path);
	if (!d)
		return 0;

	item->codes = list_alloc();
	while ((dir = readdir(d)) != NULL)
	{
		if (!(dir->d_stat.st_mode & SCE_S_IFDIR) || strcmp(dir->d_name, ".") == 0 || strcmp(dir->d_name, "..") == 0)
			continue;

		snprintf(filePath, sizeof(filePath), "%s%s/conf/TROP.SFM", item->path, dir->d_name);
		LOG("Reading %s...", filePath);

		/*parse the file and get the DOM */
		doc = xmlParseFile(filePath);
		if (!doc)
		{
			LOG("XML: could not parse file %s", filePath);
			continue;
		}

		/*Get the root element node */
		root_element = xmlDocGetRootElement(doc);
		name = _get_xml_node_value(root_element->children, BAD_CAST "title-name");
		commid = _get_xml_node_value(root_element->children, BAD_CAST "npcommid");
		snprintf(filePath, sizeof(filePath), " (%s)", commid);

		cmd = _createCmdCode(PATCH_COMMAND, name, filePath, CMD_IMP_TROPHY_HDD);
		cmd->flags = APOLLO_CODE_FLAG_PARENT;
		cmd->file = strdup(dir->d_name);

		/*free the document */
		xmlFreeDoc(doc);
		xmlCleanupParser();

		LOG("[%s] name '%s'", cmd->file, cmd->name);
		list_append(item->codes, cmd);
	}
	closedir(d);

	return list_count(item->codes);
}

int ReadTrophies(save_entry_t * game)
{
	int trop_count = 0;
	code_entry_t * trophy;
	char query[256];
	sqlite3 *db;
	sqlite3_stmt *res;

	// Import trophies from USB
	if (game->type == FILE_TYPE_MENU)
		return get_usb_trophies(game);

	snprintf(query, sizeof(query), TROPHY_PATH_HDD "db/trophy_local.db", apollo_config.user_id);
	if ((db = open_sqlite_db(query)) == NULL)
		return 0;

	game->codes = list_alloc();
/*
	trophy = _createCmdCode(PATCH_COMMAND, CHAR_ICON_SIGN " Apply Changes & Resign Trophy Set", CMD_RESIGN_TROPHY);
	list_append(game->codes, trophy);
*/
	trophy = _createCmdCode(PATCH_COMMAND, CHAR_ICON_COPY " ", _("Backup Trophy Set to Backup Storage"), CMD_CODE_NULL);
	trophy->file = strdup(game->path);
	_createOptions(trophy, _("Copy Trophy to Backup Storage"), CMD_EXP_TROPHY_USB);
	list_append(game->codes, trophy);

	trophy = _createCmdCode(PATCH_COMMAND, CHAR_ICON_ZIP " ", _("Export Trophy Set to Zip"), CMD_CODE_NULL);
	trophy->file = strdup(game->path);
	_createOptions(trophy, _("Save .Zip to Backup Storage"), CMD_ZIP_TROPHY_USB);
	list_append(game->codes, trophy);

	trophy = _createCmdCode(PATCH_NULL, NULL, NULL, CMD_CODE_NULL);
	asprintf(&trophy->name, "----- " UTF8_CHAR_STAR " %s " UTF8_CHAR_STAR " -----", _("Trophies"));
	list_append(game->codes, trophy);

	snprintf(query, sizeof(query), "SELECT title_id, npcommid, title, description, grade, unlocked, id FROM tbl_trophy_flag WHERE title_id = %d", game->blocks);

	if (sqlite3_prepare_v2(db, query, -1, &res, NULL) != SQLITE_OK)
	{
		LOG("Failed to fetch data: %s", sqlite3_errmsg(db));
		sqlite3_close(db);
		return 0;
	}

	while (sqlite3_step(res) == SQLITE_ROW)
	{
		trophy = _createCmdCode(PATCH_NULL, "   ", sqlite3_column_text(res, 2), CMD_CODE_NULL);

		asprintf(&trophy->codes, "%s\n", sqlite3_column_text(res, 3));

		switch (sqlite3_column_int(res, 4))
		{
		case 4:
			trophy->name[0] = CHAR_TRP_BRONZE;
			break;

		case 3:
			trophy->name[0] = CHAR_TRP_SILVER;
			break;

		case 2:
			trophy->name[0] = CHAR_TRP_GOLD;
			break;

		case 1:
			trophy->name[0] = CHAR_TRP_PLATINUM;
			break;

		default:
			break;
		}

		trop_count = sqlite3_column_int(res, 6);
		trophy->file = malloc(sizeof(trop_count));
		memcpy(trophy->file, &trop_count, sizeof(trop_count));

		if (!sqlite3_column_int(res, 5))
			trophy->name[1] = CHAR_TAG_LOCKED;

		// if trophy has been synced, we can't allow changes
		if (0)
			trophy->name[1] = CHAR_TRP_SYNC;
		else
			trophy->type = (sqlite3_column_int(res, 5) ? PATCH_TROP_LOCK : PATCH_TROP_UNLOCK);

		LOG("Trophy=%d [%d] '%s' (%s)", trop_count, trophy->type, trophy->name, trophy->codes);
		list_append(game->codes, trophy);
	}

	sqlite3_finalize(res);
	sqlite3_close(db);

	return list_count(game->codes);
}

static void add_vmc_import_saves(list_t* list, const char* path, const char* folder)
{
	code_entry_t * cmd;
	DIR *d;
	struct dirent *dir;
	char psvPath[256];

	snprintf(psvPath, sizeof(psvPath), "%s%s", path, folder);
	d = opendir(psvPath);

	if (!d)
		return;

	while ((dir = readdir(d)) != NULL)
	{
		if (!endsWith(dir->d_name, ".PSV") && !endsWith(dir->d_name, ".MCS") && !endsWith(dir->d_name, ".PSX") &&
			!endsWith(dir->d_name, ".PS1") && !endsWith(dir->d_name, ".MCB") && !endsWith(dir->d_name, ".PDA"))
			continue;

		cmd = _createCmdCode(PATCH_COMMAND, CHAR_ICON_COPY " ", dir->d_name, CMD_IMP_VMCSAVE);
		asprintf(&cmd->file, "%s%s%s", path, folder, dir->d_name);
		cmd->codes[1] = FILE_TYPE_PS1;
		list_append(list, cmd);

		LOG("[%s] F(%X) name '%s'", cmd->file, cmd->flags, cmd->name+2);
	}

	closedir(d);
}

static void read_vmc_files(const char* path, list_t* list)
{
	save_entry_t *item;
	DIR *d;
	struct dirent *dir;
	char vmcPath[256];

	// the cards on the device being listed ("uma0:data/savegames/" -> uma0:data/PS1/VMC/)
	snprintf(vmcPath, sizeof(vmcPath), "%.*sdata/PS1/VMC/", (int)(strchr(path, ':') - path + 1), path);
	d = opendir(vmcPath);

	if (!d)
		return;

	while ((dir = readdir(d)) != NULL)
	{
		if (!endsWith(dir->d_name, ".VMP") && !endsWith(dir->d_name, ".MCR") && !endsWith(dir->d_name, ".GME") &&
			!endsWith(dir->d_name, ".VM1") && !endsWith(dir->d_name, ".MCD") && !endsWith(dir->d_name, ".VGS") &&
			!endsWith(dir->d_name, ".VMC") && !endsWith(dir->d_name, ".BIN") && !endsWith(dir->d_name, ".SRM"))
			continue;

		item = _createSaveEntry(SAVE_FLAG_PS1 | SAVE_FLAG_VMC, NULL, dir->d_name);
		item->type = FILE_TYPE_VMC;
		item->title_id = strdup("VMC");
		item->dir_name = strdup(PS1_SAVES_PATH_HDD);
		asprintf(&item->path, "%s%s", vmcPath, dir->d_name);
		list_append(list, item);

		LOG("[%s] F(%X) name '%s'", item->path, item->flags, item->name);
	}

	closedir(d);
}

static void read_vmu_files(const char* userPath, list_t* list, int flags)
{
	save_entry_t *item;
	DIR *d;
	FILE *fp;
	struct dirent *dir;
	char vmuPath[256];
	uint8_t sig[16];

	d = opendir(userPath);

	if (!d)
		return;

	while ((dir = readdir(d)) != NULL)
	{
		if (!(dir->d_stat.st_mode & SCE_S_IFREG) || dir->d_stat.st_size != VMU_SIZE ||
			!(endsWith(dir->d_name, ".VMU") || endsWith(dir->d_name, ".DCM") || endsWith(dir->d_name, ".BIN")))
			continue;

		snprintf(vmuPath, sizeof(vmuPath), "%s%s", userPath, dir->d_name);
		if ((fp = fopen(vmuPath, "rb")) == NULL)
			continue;

		// the root block signature reads the same in raw and .DCM byte order
		memset(sig, 0, sizeof(sig));
		fseek(fp, VMU_ROOT_BLOCK * VMU_BLOCK_SIZE, SEEK_SET);
		fread(sig, 1, sizeof(sig), fp);
		fclose(fp);

		if (memcmp(sig, "UUUUUUUUUUUUUUUU", sizeof(sig)) != 0)
			continue;

		item = _createSaveEntry(SAVE_FLAG_DC | SAVE_FLAG_VMC | flags, NULL, dir->d_name);
		item->type = FILE_TYPE_VMC;
		item->title_id = strdup("VMU");
		item->dir_name = strdup(DC_SAVES_PATH_USB);
		item->path = strdup(vmuPath);
		list_append(list, item);

		LOG("[%s] F(%X) name '%s'", item->path, item->flags, item->name);
	}

	closedir(d);
}

int ReadVmcCodes(save_entry_t * save)
{
	code_entry_t * cmd;
	char filePath[256];

	save->codes = list_alloc();

	if (save->type == FILE_TYPE_MENU)
	{
		add_vmc_import_saves(save->codes, save->path, PS1_SAVES_PATH_USB);
		if (!list_count(save->codes))
		{
			list_free(save->codes);
			save->codes = NULL;
			return 0;
		}

		list_bubbleSort(save->codes, &sortCodeList_Compare);

		return list_count(save->codes);
	}

	cmd = _createCmdCode(PATCH_COMMAND, CHAR_ICON_SIGN " ", _("Apply Changes"), CMD_RESIGN_SAVE);
	list_append(save->codes, cmd);

	cmd = _createCmdCode(PATCH_COMMAND, CHAR_ICON_USER " ", _("View Save Details"), CMD_VIEW_DETAILS);
	list_append(save->codes, cmd);

	cmd = _createCmdCode(PATCH_COMMAND, CHAR_ICON_WARN " ", _("Delete Save Game"), CMD_DELETE_SAVE);
	list_append(save->codes, cmd);

	cmd = _createCmdCode(PATCH_NULL, NULL, NULL, CMD_CODE_NULL);
	asprintf(&cmd->name, "----- " UTF8_CHAR_STAR " %s " UTF8_CHAR_STAR " -----", _("Save Backup"));
	list_append(save->codes, cmd);

	if (apollo_config.ftp_url[0])
	{
		cmd = _createCmdCode(PATCH_COMMAND, CHAR_ICON_NET " ", _("Upload save backup to FTP"), CMD_UPLOAD_SAVE);
		list_append(save->codes, cmd);
	}

	cmd = _createCmdCode(PATCH_COMMAND, CHAR_ICON_COPY " ", _("Export save game to MCS format"), CMD_CODE_NULL);
	_createOptions(cmd, _("Copy Save to Backup Storage"), CMD_EXP_VMCSAVE);
	cmd->options[0].id = PS1SAVE_MCS;
	list_append(save->codes, cmd);

	cmd = _createCmdCode(PATCH_COMMAND, CHAR_ICON_COPY " ", _("Export save game to PSV format"), CMD_CODE_NULL);
	_createOptions(cmd, _("Copy Save to Backup Storage"), CMD_EXP_VMCSAVE);
	cmd->options[0].id = PS1SAVE_PSV;
	list_append(save->codes, cmd);

	cmd = _createCmdCode(PATCH_COMMAND, CHAR_ICON_COPY " ", _("Export save game to PSX format"), CMD_CODE_NULL);
	_createOptions(cmd, _("Copy Save to Backup Storage"), CMD_EXP_VMCSAVE);
	cmd->options[0].id = PS1SAVE_AR;
	list_append(save->codes, cmd);

	_addVmcHexEditCommand(save);
	_addVmcCheatCodes(save);

	LOG("Loaded %ld codes", list_count(save->codes));

	return list_count(save->codes);
}

static char* get_dcsave_title(const char* path)
{
	vmu_dirent_t ent;
	vms_header_t vms;
	vmi_info_t info;
	uint8_t *buf, *data;
	size_t len, dlen;
	char *title = NULL;

	if (read_buffer(path, &buf, &len) < 0)
		return NULL;

	if (endsWith(path, ".VMI") && vmi_decode(buf, len, &ent, &info) == 0 && info.description[0])
		title = sjis2utf8(info.description);

	if (endsWith(path, ".DCI") && dci_decode(buf, len, &ent, &data, &dlen) == 0)
	{
		if (vms_parse(data, dlen, vms_header_offset(&ent), &vms) == 0 && vms.desc_dc[0])
			title = sjis2utf8(vms.desc_dc);

		free(data);
	}
	free(buf);

	return title;
}

static void add_vmu_import_saves(list_t* list, const char* path, const char* folder)
{
	code_entry_t * cmd;
	DIR *d;
	struct dirent *dir;
	char *title;
	char dcPath[256];

	snprintf(dcPath, sizeof(dcPath), "%s%s", path, folder);
	d = opendir(dcPath);

	if (!d)
		return;

	while ((dir = readdir(d)) != NULL)
	{
		if (!(dir->d_stat.st_mode & SCE_S_IFREG) || !(endsWith(dir->d_name, ".DCI") || endsWith(dir->d_name, ".VMI")))
			continue;

		snprintf(dcPath, sizeof(dcPath), "%s%s%s", path, folder, dir->d_name);
		title = get_dcsave_title(dcPath);

		cmd = _createCmdCode(PATCH_COMMAND, NULL, NULL, CMD_IMP_VMUSAVE);
		asprintf(&cmd->name, CHAR_ICON_COPY " %s%s%s%s", dir->d_name, title ? " (" : "", title ? title : "", title ? ")" : "");
		cmd->file = strdup(dcPath);
		list_append(list, cmd);
		free(title);

		LOG("[%s] F(%X) name '%s'", cmd->file, cmd->flags, cmd->name+2);
	}

	closedir(d);
}

int ReadVmuCodes(save_entry_t * save)
{
	code_entry_t * cmd;

	save->codes = list_alloc();

	if (save->type == FILE_TYPE_MENU)
	{
		add_vmu_import_saves(save->codes, save->path, DC_SAVES_PATH_USB);
		if (!list_count(save->codes))
		{
			list_free(save->codes);
			save->codes = NULL;
			return 0;
		}

		list_bubbleSort(save->codes, &sortCodeList_Compare);

		return list_count(save->codes);
	}

	cmd = _createCmdCode(PATCH_COMMAND, CHAR_ICON_SIGN " ", _("Apply Changes"), CMD_RESIGN_SAVE);
	list_append(save->codes, cmd);

	cmd = _createCmdCode(PATCH_COMMAND, CHAR_ICON_USER " ", _("View Save Details"), CMD_VIEW_DETAILS);
	list_append(save->codes, cmd);

	cmd = _createCmdCode(PATCH_COMMAND, CHAR_ICON_WARN " ", _("Delete Save Game"), CMD_DELETE_SAVE);
	list_append(save->codes, cmd);

	cmd = _createCmdCode(PATCH_NULL, NULL, NULL, CMD_CODE_NULL);
	asprintf(&cmd->name, "----- " UTF8_CHAR_STAR " %s " UTF8_CHAR_STAR " -----", _("Save Backup"));
	list_append(save->codes, cmd);

	cmd = _createCmdCode(PATCH_COMMAND, CHAR_ICON_COPY " ", _("Export save game to .DCI format"), CMD_CODE_NULL);
	_createOptions(cmd, _("Copy Save to Backup Storage"), CMD_EXP_VMUSAVE);
	cmd->options[0].id = FILE_TYPE_DCI;
	list_append(save->codes, cmd);

	cmd = _createCmdCode(PATCH_COMMAND, CHAR_ICON_COPY " ", _("Export save game to .VMI/.VMS format"), CMD_CODE_NULL);
	_createOptions(cmd, _("Copy Save to Backup Storage"), CMD_EXP_VMUSAVE);
	cmd->options[0].id = FILE_TYPE_VMI;
	list_append(save->codes, cmd);

	_addVmcHexEditCommand(save);
	_addVmcCheatCodes(save);

	LOG("Loaded %ld codes", list_count(save->codes));

	return list_count(save->codes);
}

/*
 * Function:		ReadOnlineSaves()
 * File:			saves.c
 * Project:			Apollo PS3
 * Description:		Downloads an entire NCL file into an array of code_entry
 * Arguments:
 *	filename:		File name ncl
 *	_count_count:	Pointer to int (set to the number of codes within the ncl)
 * Return:			Returns an array of code_entry, null if failed to load
 */
// The official online database's lists are cached for a day (ONLINE_CACHE_TIMEOUT)
int is_official_db(const char* url)
{
	return (strncmp(url, ONLINE_URL, strlen(ONLINE_URL)) == 0);
}

int ReadOnlineSaves(save_entry_t * game)
{
	code_entry_t* item;
	option_value_t* optval;
	char path[256];
	int official = is_official_db(game->path);

	// other databases (FTP, a LAN host, a custom URL) aren't cached: their own file
	snprintf(path, sizeof(path), APOLLO_LOCAL_CACHE "%s%s.txt", official ? "" : "URL_", game->title_id);

	if (official && file_exists(path) == SUCCESS)
	{
		struct stat stats;
		stat(path, &stats);
		// re-download if file is +1 day old
		if ((stats.st_mtime + ONLINE_CACHE_TIMEOUT) < time(NULL))
			http_download(game->path, "saves.txt", path, 1);
	}
	else
	{
		if (!http_download(game->path, "saves.txt", path, 1))
			return 0;
	}

	char *data = readTextFile(path);
	if (!data)
		return 0;
	
	game->codes = list_alloc();

	for (char *ptr, *line = strtok(data, "\r\n"); line; line = strtok(NULL, "\r\n"))
	{
		// skip invalid lines
		if ((ptr = strchr(line, '=')) == NULL)
			continue;

		*ptr++ = 0;

		item = _createCmdCode(PATCH_COMMAND, CHAR_ICON_ZIP " ", ptr, CMD_CODE_NULL);
		item->file = strdup(line);

		_createOptions(item, _("Download to Backup Storage"), CMD_DOWNLOAD_USB);
		optval = malloc(sizeof(option_value_t));
		if (apollo_config.online_opt && game->flags & (SAVE_FLAG_PSV|SAVE_FLAG_PSP))
		{
			asprintf(&optval->name, "%s (ux0:%s/)", _("Download to User Storage"), (item->flags & SAVE_FLAG_PSP) ? "pspemu" : "user");
			asprintf(&optval->value, "%c%c", CMD_DOWNLOAD_HDD, STORAGE_UX0);
		}
		else
		{
			asprintf(&optval->name, "%s (ux0:data/)", _("Download to User Storage"));
			asprintf(&optval->value, "%c%c", CMD_DOWNLOAD_USB, STORAGE_UX0);
		}
		list_append(item->options[0].opts, optval);
		list_append(game->codes, item);

		LOG("[%s%s] %s", game->path, item->file, item->name + 1);
	}

	free(data);
	LOG("Loaded %d saves", list_count(game->codes));

	return (list_count(game->codes));
}

list_t * ReadBackupList(const char* userPath)
{
	save_entry_t * item;
	code_entry_t * cmd;
	list_t *list = list_alloc();

	const char* devs[MAX_BACKUP_DEVICES];
	int devcount = get_backup_devices(devs);

	// the archives, .CSO and .ISO tools: one entry per backup storage device
	for (int i = 0; i < devcount; i++)
	{
		item = _createSaveEntry(SAVE_FLAG_ZIP, CHAR_ICON_ZIP " ", _("Extract Archives (RAR, Zip, 7z)"));
		asprintf(&item->path, "%s:data/", devs[i]);
		item->title_id = strdup(item->path);
		item->type = FILE_TYPE_ZIP;
		list_append(list, item);
	}

	item = _createSaveEntry(SAVE_FLAG_PSV, CHAR_ICON_COPY " ", _("Export NoNpDRM Licenses to zRIF"));
	item->path = strdup(PSV_LICENSE_PATH);
	item->title_id = strdup(item->path);
	item->type = FILE_TYPE_RIF;
	list_append(list, item);

	item = _createSaveEntry(SAVE_FLAG_PSV, CHAR_ICON_COPY " ", _("Export NoNpDRM Licenses to zRIF"));
	item->path = strdup("ux0:nonpdrm/license/");
	item->title_id = strdup("ux0:nonpdrm/");
	item->type = FILE_TYPE_RIF;
	list_append(list, item);

	// the URL Downloader asks for the device to download to
	item = _createSaveEntry(0, CHAR_ICON_NET " ", _("Network Tools (Downloader, Web Server)"));
	item->path = strdup(UX0_PATH);
	item->type = FILE_TYPE_NET;
	list_append(list, item);

	item = _createSaveEntry(SAVE_FLAG_PSP, CHAR_ICON_COPY " ", _("Manage PSP Key Dumper tools"));
	asprintf(&item->path, PSP_EMULATOR_PATH, "ux0");
	item->title_id = strdup(item->path);
	item->type = FILE_TYPE_PRX;
	list_append(list, item);

	for (int i = 0; i < devcount; i++)
	{
		item = _createSaveEntry(SAVE_FLAG_PSP, CHAR_ICON_COPY " ", _("Decompress .CSO to .ISO"));
		asprintf(&item->path, PSP_EMULATOR_PATH "ISO/", devs[i]);
		asprintf(&item->title_id, PSP_EMULATOR_PATH, devs[i]);
		item->type = FILE_TYPE_CSO;
		list_append(list, item);

		item = _createSaveEntry(SAVE_FLAG_PSP, CHAR_ICON_COPY " ", _("Compress .ISO to .CSO"));
		asprintf(&item->path, PSP_EMULATOR_PATH "ISO/", devs[i]);
		asprintf(&item->title_id, PSP_EMULATOR_PATH, devs[i]);
		item->type = FILE_TYPE_ISO;
		list_append(list, item);
	}

	return list;
}

static size_t load_iso_files(save_entry_t * bup, int type)
{
	DIR *d;
	struct dirent *dir;
	code_entry_t * cmd;
	char tmp[256];

	bup->codes = list_alloc();
	LOG("Loading files from '%s'...", bup->path);

	d = opendir(bup->path);
	if (d)
	{
		while ((dir = readdir(d)) != NULL)
		{
			if ((type == FILE_TYPE_ISO && !endsWith(dir->d_name, ".ISO")) || (type == FILE_TYPE_CSO && !endsWith(dir->d_name, ".CSO")))
				continue;

			snprintf(tmp, sizeof(tmp), _("Convert %s"), dir->d_name);
			cmd = _createCmdCode(PATCH_COMMAND, CHAR_ICON_COPY " ", tmp, (type == FILE_TYPE_ISO) ? CMD_CONV_ISO2CSO : CMD_CONV_CSO2ISO);
			asprintf(&cmd->file, "%s%s", bup->path, dir->d_name);

			LOG("[%s] name '%s'", cmd->file, cmd->name +2);
			list_append(bup->codes, cmd);
		}
		closedir(d);
	}

	if (!list_count(bup->codes))
	{
		list_free(bup->codes);
		bup->codes = NULL;
		return 0;
	}

	LOG("%ld items loaded", list_count(bup->codes));

	return list_count(bup->codes);
}

int ReadBackupCodes(save_entry_t * bup)
{
	code_entry_t * cmd;
	char tmp[256];

	switch(bup->type)
	{
	case FILE_TYPE_ZIP:
		break;

	case FILE_TYPE_ISO:
	case FILE_TYPE_CSO:
		return load_iso_files(bup, bup->type);

	case FILE_TYPE_NET:
		bup->codes = list_alloc();
		cmd = _createCmdCode(PATCH_COMMAND, CHAR_ICON_NET " ", _("URL link Downloader (http, https, ftp, ftps)"), CMD_CODE_NULL);
		_createOptions(cmd, _("Download to Backup Storage"), CMD_URL_DOWNLOAD);
		list_append(bup->codes, cmd);
		cmd = _createCmdCode(PATCH_COMMAND, CHAR_ICON_NET " ", _("Local Web Server (full system access)"), CMD_NET_WEBSERVER);
		list_append(bup->codes, cmd);
		cmd = _createCmdCode(PATCH_COMMAND, CHAR_ICON_NET " ", _("LAN Save Sharing: Connect to a host"), CMD_NET_LAN_CONNECT);
		list_append(bup->codes, cmd);
		cmd = _createCmdCode(PATCH_COMMAND, CHAR_ICON_NET " ", _("LAN Save Sharing: Start host mode"), CMD_NET_LAN_HOST);
		list_append(bup->codes, cmd);
		return list_count(bup->codes);

	case FILE_TYPE_PRX:
		bup->codes = list_alloc();
		cmd = _createCmdCode(PATCH_COMMAND, CHAR_ICON_USER " ", _("Install Save-game Key Dumper plugin"), CMD_SETUP_PLUGIN);
		cmd->codes[1] = 1;
		list_append(bup->codes, cmd);
		cmd = _createCmdCode(PATCH_COMMAND, CHAR_ICON_LOCK " ", _("Disable Save-game Key Dumper plugin"), CMD_SETUP_PLUGIN);
		cmd->codes[1] = 0;
		list_append(bup->codes, cmd);
		cmd = _createCmdCode(PATCH_COMMAND, CHAR_ICON_USER " ", _("Install PSP FuseID Dumper application"), CMD_SETUP_FUSEDUMP);
		list_append(bup->codes, cmd);

		return list_count(bup->codes);

	case FILE_TYPE_RIF:
		bup->codes = list_alloc();
		LOG("Getting .rifs from '%s'...", bup->path);

		char* filename;
		list_t* file_list = list_alloc();
		_walk_dir_list("", bup->path, "*.rif", file_list);

		if (!list_count(file_list))
		{
			asprintf(&filename, "%s --- No .rif licenses found ---", bup->path);
			list_append(file_list, filename);
		}

		for (list_node_t* node = list_head(file_list); (filename = list_get(node)); node = list_next(node))
		{
			snprintf(tmp, sizeof(tmp), "%s", filename + strlen(bup->path));
			*strrchr(tmp, '/') = 0;
			cmd = _createCmdCode(PATCH_COMMAND, CHAR_ICON_USER " ", tmp, CMD_EXP_LIC_ZRIF);
			cmd->file = filename;
			list_append(bup->codes, cmd);

			LOG("[%s] name '%s'", cmd->file, cmd->name +2);
		}

		list_free(file_list);
		return list_count(bup->codes);

	default:
		return 0;
	}

	bup->codes = list_alloc();

	LOG("Loading files from '%s'...", bup->path);

	DIR *d;
	struct dirent *dir;
	d = opendir(bup->path);

	if (d)
	{
		while ((dir = readdir(d)) != NULL)
		{
			if (!(dir->d_stat.st_mode & SCE_S_IFREG) ||
				(!endsWith(dir->d_name, ".RAR") && !endsWith(dir->d_name, ".ZIP") && !endsWith(dir->d_name, ".7Z")))
				continue;

			snprintf(tmp, sizeof(tmp), _("Extract %s"), dir->d_name);
			cmd = _createCmdCode(PATCH_COMMAND, CHAR_ICON_ZIP " ", tmp, CMD_EXTRACT_ARCHIVE);
			asprintf(&cmd->file, "%s%s", bup->path, dir->d_name);

			LOG("[%s] name '%s'", cmd->file, cmd->name +2);
			list_append(bup->codes, cmd);
		}
		closedir(d);
	}

	if (!list_count(bup->codes))
	{
		list_free(bup->codes);
		bup->codes = NULL;
		return 0;
	}

	LOG("%ld items loaded", list_count(bup->codes));

	return list_count(bup->codes);
}

/*
 * Function:		UnloadGameList()
 * File:			saves.c
 * Project:			Apollo PS3
 * Description:		Free entire array of game_entry
 * Arguments:
 *	list:			Array of game_entry to free
 *	count:			number of game entries
 * Return:			void
 */
void UnloadGameList(list_t * list)
{
	list_node_t *node;
	save_entry_t *item;

	for (node = list_head(list); (item = list_get(node)); node = list_next(node))
	{
		free(item->name);
		free(item->path);
		free(item->dir_name);
		free(item->title_id);

		apollo_free_code_list(item->codes, list_head(item->codes));
		item->codes = NULL;

		free(item);
	}

	list_free(list);

	LOG("UnloadGameList() :: Successfully unloaded game list");
}

int sortCodeList_Compare(const void* a, const void* b)
{
	return strcasecmp(((code_entry_t*) a)->name, ((code_entry_t*) b)->name);
}

/*
 * Function:		qsortSaveList_Compare()
 * File:			saves.c
 * Project:			Apollo PS3
 * Description:		Compares two game_entry for QuickSort
 * Arguments:
 *	a:				First code
 *	b:				Second code
 * Return:			1 if greater, -1 if less, or 0 if equal
 */
int sortSaveList_Compare(const void* a, const void* b)
{
	return strcasecmp(((save_entry_t*) a)->name, ((save_entry_t*) b)->name);
}

int sortSaveList_Compare_TitleID(const void* a, const void* b)
{
	char* ta = ((save_entry_t*) a)->title_id;
	char* tb = ((save_entry_t*) b)->title_id;

	if (!ta)
		return (-1);

	if (!tb)
		return (1);

	int ret = strcasecmp(ta, tb);

	return (ret ? ret : sortSaveList_Compare(a, b));
}

static int parseTypeFlags(int flags)
{
	if (flags & SAVE_FLAG_VMC)
		return 5;
	else if (flags & SAVE_FLAG_DC)
		return 4;
	else if (flags & SAVE_FLAG_PS1)
		return 3;
	else if (flags & SAVE_FLAG_PSP)
		return 2;
	else if (flags & SAVE_FLAG_PSV)
		return 1;

	return 0;
}

int sortSaveList_Compare_Type(const void* a, const void* b)
{
	int ta = parseTypeFlags(((save_entry_t*) a)->flags);
	int tb = parseTypeFlags(((save_entry_t*) b)->flags);

	if (ta == tb)
		return sortSaveList_Compare(a, b);
	else if (ta < tb)
		return -1;
	else
		return 1;
}

static void read_usb_encrypted_saves(const char* userPath, list_t *list, uint64_t account)
{
	DIR *d, *d2;
	struct dirent *dir, *dir2;
	save_entry_t *item;
	char savePath[256];

	d = opendir(userPath);

	if (!d)
		return;

	while ((dir = readdir(d)) != NULL)
	{
		if (dir->d_stat.st_mode & SCE_S_IFDIR || strcmp(dir->d_name, ".") == 0 || strcmp(dir->d_name, "..") == 0)
			continue;

		snprintf(savePath, sizeof(savePath), "%s%s", userPath, dir->d_name);
		d2 = opendir(savePath);

		if (!d2)
			continue;

		LOG("Reading %s...", savePath);

		while ((dir2 = readdir(d2)) != NULL)
		{
			if (!(dir2->d_stat.st_mode & SCE_S_IFREG) || endsWith(dir2->d_name, ".bin"))
				continue;

			snprintf(savePath, sizeof(savePath), "%s%s/%s.bin", userPath, dir->d_name, dir2->d_name);
			if (file_exists(savePath) != SUCCESS)
				continue;

			snprintf(savePath, sizeof(savePath), "%s/%s", dir->d_name, dir2->d_name);
			item = _createSaveEntry(SAVE_FLAG_PSV | SAVE_FLAG_LOCKED, "(Encrypted) ", savePath);
			item->type = FILE_TYPE_PSV;

			asprintf(&item->path, "%s%s/", userPath, dir->d_name);
			asprintf(&item->title_id, "%.9s", dir->d_name);
			item->dir_name = strdup(dir2->d_name);

			if (apollo_config.account_id == account)
				item->flags |= SAVE_FLAG_OWNER;

			snprintf(savePath, sizeof(savePath), "%s%s/%s", userPath, dir->d_name, dir2->d_name);
			
			uint64_t size = 0;
			get_file_size(savePath, &size);
//			item->blocks = size / ORBIS_SAVE_DATA_BLOCK_SIZE;

			LOG("[%s] F(%X) name '%s'", item->title_id, item->flags, item->name);
			list_append(list, item);

		}
		closedir(d2);
	}

	closedir(d);
}

static void read_psp_savegames(const char* userPath, list_t *list, int flags)
{
	DIR *d;
	struct dirent *dir;
	save_entry_t *item;
	char sfoPath[256];

	d = opendir(userPath);

	if (!d)
		return;

	while ((dir = readdir(d)) != NULL)
	{
		if (!(dir->d_stat.st_mode & SCE_S_IFDIR) || strcmp(dir->d_name, ".") == 0 || strcmp(dir->d_name, "..") == 0)
			continue;

		snprintf(sfoPath, sizeof(sfoPath), "%s%s/PARAM.SFO", userPath, dir->d_name);
		if (file_exists(sfoPath) != SUCCESS)
			continue;

		LOG("Reading %s...", sfoPath);
		sfo_context_t* sfo = sfo_alloc();
		if (sfo_read(sfo, sfoPath) < 0) {
			LOG("Unable to read from '%s'", sfoPath);
			sfo_free(sfo);
			continue;
		}

		snprintf(sfoPath, sizeof(sfoPath), "%s%s/SCEVMC0.VMP", userPath, dir->d_name);
		if ((strcmp((char*) sfo_get_param_value(sfo, "SAVEDATA_FILE_LIST"), "CONFIG.BIN") == 0) &&
			(file_exists(sfoPath) == SUCCESS))
		{
			item = _createSaveEntry(SAVE_FLAG_PS1 | flags, NULL, sfo_get_param_value(sfo, "TITLE"));
			item->type = FILE_TYPE_PSP;
			item->dir_name = strdup((char*) sfo_get_param_value(sfo, "SAVEDATA_DIRECTORY"));
			asprintf(&item->title_id, "%.9s", item->dir_name);
			asprintf(&item->path, "%s%s/", userPath, dir->d_name);
			list_append(list, item);

			snprintf(sfoPath, sizeof(sfoPath), "%s (MemCard)", sfo_get_param_value(sfo, "TITLE"));
			item = _createSaveEntry(SAVE_FLAG_PS1 | SAVE_FLAG_VMC | flags, NULL, sfoPath);
			item->type = FILE_TYPE_VMC;
			item->dir_name = strdup((char*) sfo_get_param_value(sfo, "SAVEDATA_DIRECTORY"));
			item->title_id = strdup("VMC 0");
			asprintf(&item->path, "%s%s/SCEVMC0.VMP", userPath, dir->d_name);
			list_append(list, item);

			item = _createSaveEntry(SAVE_FLAG_PS1 | SAVE_FLAG_VMC | flags, NULL, sfoPath);
			item->type = FILE_TYPE_VMC;
			item->dir_name = strdup((char*) sfo_get_param_value(sfo, "SAVEDATA_DIRECTORY"));
			item->title_id = strdup("VMC 1");
			asprintf(&item->path, "%s%s/SCEVMC1.VMP", userPath, dir->d_name);
		}
		else
		{
			item = _createSaveEntry(SAVE_FLAG_PSP | flags, NULL, (char*) sfo_get_param_value(sfo, "TITLE"));
			item->type = FILE_TYPE_PSP;
			item->dir_name = strdup((char*) sfo_get_param_value(sfo, "SAVEDATA_DIRECTORY"));
			asprintf(&item->title_id, "%.9s", item->dir_name);
			asprintf(&item->path, "%s%s/", userPath, dir->d_name);

			char *tmp = strchr(item->name, '\n');
			if (tmp)
				*tmp = ' ';
		}

		sfo_free(sfo);
		LOG("[%s] F(%X) name '%s'", item->title_id, item->flags, item->name);
		list_append(list, item);
	}

	closedir(d);
}

static void read_usb_savegames(const char* userPath, list_t *list, sqlite3 *db)
{
	DIR *d;
	struct dirent *dir;
	save_entry_t *item;
	char sfoPath[256];

	d = opendir(userPath);

	if (!d)
		return;

	while ((dir = readdir(d)) != NULL)
	{
		if (!(dir->d_stat.st_mode & SCE_S_IFDIR) || strcmp(dir->d_name, ".") == 0 || strcmp(dir->d_name, "..") == 0)
			continue;

		snprintf(sfoPath, sizeof(sfoPath), "%s%s/sce_sys/param.sfo", userPath, dir->d_name);
		if (file_exists(sfoPath) != SUCCESS)
			continue;

		LOG("Reading %s...", sfoPath);

		sfo_context_t* sfo = sfo_alloc();
		if (sfo_read(sfo, sfoPath) < 0) {
			LOG("Unable to read from '%s'", sfoPath);
			sfo_free(sfo);
			continue;
		}

		char *sfo_data = (char*)(sfo_get_param_value(sfo, "PARAMS") + 0x28);
		item = _createSaveEntry(SAVE_FLAG_PSV, NULL, get_appdb_title(db, sfo_data, sfoPath) ? sfoPath : sfo_data);
		item->type = FILE_TYPE_PSV;
		asprintf(&item->path, "%s%s/", userPath, dir->d_name);
		asprintf(&item->title_id, "%.9s", sfo_data);

		sfo_data = (char*)(sfo_get_param_value(sfo, "PARENT_DIRECTORY") + 1);
		item->dir_name = strdup(sfo_data);

		uint64_t* int_data = (uint64_t*) sfo_get_param_value(sfo, "ACCOUNT_ID");
		if (int_data && (apollo_config.account_id == *int_data))
			item->flags |= SAVE_FLAG_OWNER;

		sfo_free(sfo);
			
		LOG("[%s] F(%X) name '%s'", item->title_id, item->flags, item->name);
		list_append(list, item);
	}

	closedir(d);
}

static void read_hdd_savegames(const char* userPath, list_t *list)
{
	char sfoPath[256];
	save_entry_t *item;
	sqlite3_stmt *res;
	sqlite3 *db = open_sqlite_db(userPath);

	if (!db)
		return;

	int rc = sqlite3_prepare_v2(db, "SELECT a.titleId, val, title, iconPath FROM tbl_appinfo_icon AS a, tbl_appinfo AS b "
		" WHERE (type = 0) AND (a.titleId = b.titleId) AND (a.titleid NOT LIKE 'NPX%') AND (key = 278217076)", -1, &res, NULL);
	if (rc != SQLITE_OK)
	{
		LOG("Failed to fetch data: %s", sqlite3_errmsg(db));
		sqlite3_close(db);
		return;
	}

	while (sqlite3_step(res) == SQLITE_ROW)
	{
		item = _createSaveEntry(SAVE_FLAG_PSV | SAVE_FLAG_HDD, NULL, (const char*) sqlite3_column_text(res, 2));
		item->type = FILE_TYPE_PSV;
		item->dir_name = strdup((const char*) sqlite3_column_text(res, 1));
		item->title_id = strdup((const char*) sqlite3_column_text(res, 0));
		item->blocks = 1; //sqlite3_column_int(res, 3);
		asprintf(&item->path, APOLLO_SANDBOX_PATH, item->dir_name);

		sfo_context_t* sfo = sfo_alloc();
		snprintf(sfoPath, sizeof(sfoPath), APOLLO_SANDBOX_PATH "sce_sys/param.sfo", item->dir_name);
		if (file_exists(sfoPath) == SUCCESS && sfo_read(sfo, sfoPath) == SUCCESS)
		{
			uint64_t* int_data = (uint64_t*) sfo_get_param_value(sfo, "ACCOUNT_ID");
			if (int_data && (apollo_config.account_id == *int_data))
				item->flags |= SAVE_FLAG_OWNER;
		}
		sfo_free(sfo);

		LOG("[%s] F(%X) {%d} '%s'", item->title_id, item->flags, item->blocks, item->name);
		list_append(list, item);
	}

	sqlite3_finalize(res);
	sqlite3_close(db);
}

/*
 * Function:		ReadUserList()
 * File:			saves.c
 * Project:			Apollo PS3
 * Description:		Reads the entire userlist folder into a game_entry array
 * Arguments:
 *	gmc:			Set as the number of games read
 * Return:			Pointer to array of game_entry, null if failed
 */
list_t * ReadUsbList(const char* userPath)
{
	save_entry_t *item;
	code_entry_t *cmd;
	list_t *list;
	sqlite3* appdb;
	char path[256];

	// an empty path is no source: opendir("") would read the current folder
	if (!userPath[0] || dir_exists(userPath) != SUCCESS)
		return NULL;

	list = list_alloc();

	item = _createSaveEntry(SAVE_FLAG_PSV, CHAR_ICON_COPY " ", _("Bulk Save Management"));
	item->type = FILE_TYPE_MENU;
	item->codes = list_alloc();
	item->path = strdup(userPath);
	//bulk management hack
	item->dir_name = malloc(sizeof(void**));
	((void**)item->dir_name)[0] = list;

	cmd = _createCmdCode(PATCH_COMMAND, CHAR_ICON_SIGN " ", _("Resign selected Saves"), CMD_RESIGN_SAVES);
	list_append(item->codes, cmd);

	cmd = _createCmdCode(PATCH_COMMAND, CHAR_ICON_SIGN " ", _("Resign all Saves"), CMD_RESIGN_ALL_SAVES);
	list_append(item->codes, cmd);

	cmd = _createCmdCode(PATCH_COMMAND, NULL, NULL, CMD_COPY_SAVES_HDD);
	asprintf(&cmd->name, CHAR_ICON_COPY " %s (ux0:user/)", _("Copy selected Saves to User Storage"));
	list_append(item->codes, cmd);

	cmd = _createCmdCode(PATCH_COMMAND, NULL, NULL, CMD_COPY_ALL_SAVES_HDD);
	asprintf(&cmd->name, CHAR_ICON_COPY " %s (ux0:user/)", _("Copy all Saves to User Storage"));
	list_append(item->codes, cmd);

	cmd = _createCmdCode(PATCH_COMMAND, CHAR_ICON_NET " ", _("Start local Web Server"), CMD_SAVE_WEBSERVER);
	list_append(item->codes, cmd);

	cmd = _createCmdCode(PATCH_COMMAND, CHAR_ICON_LOCK " ", _("Dump all Save Fingerprints"), CMD_DUMP_FINGERPRINTS);
	list_append(item->codes, cmd);
	list_append(list, item);

	appdb = open_sqlite_db(USER_PATH_HDD);
	read_usb_savegames(userPath, list, appdb);
	read_psp_savegames(userPath, list, 0);
	read_vmc_files(userPath, list);

	// the VMUs on the device being listed
	snprintf(path, sizeof(path), "%.*sdata/DC/VMU/", (int)(strchr(userPath, ':') - userPath + 1), userPath);
	read_vmu_files(path, list, 0);
	sqlite3_close(appdb);

	return list;
}

list_t * ReadUserList(const char* userPath)
{
	save_entry_t *item;
	code_entry_t *cmd;
	list_t *list;

	if (file_exists(userPath) != SUCCESS)
		return NULL;

	list = list_alloc();

	item = _createSaveEntry(SAVE_FLAG_PSV, CHAR_ICON_COPY " ", _("Bulk Save Management"));
	item->type = FILE_TYPE_MENU;
	item->codes = list_alloc();
	item->path = strdup(userPath);
	//bulk management hack
	item->dir_name = malloc(sizeof(void**));
	((void**)item->dir_name)[0] = list;

	cmd = _createCmdCode(PATCH_COMMAND, CHAR_ICON_COPY " ", _("Copy selected Saves to Backup Storage"), CMD_CODE_NULL);
	_createOptions(cmd, _("Copy Saves to Backup Storage"), CMD_COPY_SAVES_USB);
	list_append(item->codes, cmd);

	cmd = _createCmdCode(PATCH_COMMAND, CHAR_ICON_COPY " ", _("Copy all Saves to Backup Storage"), CMD_CODE_NULL);
	_createOptions(cmd, _("Copy Saves to Backup Storage"), CMD_COPY_ALL_SAVES_USB);
	list_append(item->codes, cmd);

	if (apollo_config.ftp_url[0])
	{
		cmd = _createCmdCode(PATCH_COMMAND, CHAR_ICON_NET " ", _("Upload selected Saves to FTP"), CMD_UPLOAD_SAVES);
		list_append(item->codes, cmd);

//		cmd = _createCmdCode(PATCH_COMMAND, CHAR_ICON_NET " ", _("Upload all Saves to FTP"), CMD_UPLOAD_ALL_SAVES);
//		list_append(item->codes, cmd);
	}

	cmd = _createCmdCode(PATCH_COMMAND, CHAR_ICON_NET " ", _("Start local Web Server"), CMD_SAVE_WEBSERVER);
	list_append(item->codes, cmd);

	cmd = _createCmdCode(PATCH_COMMAND, CHAR_ICON_LOCK " ", _("Dump all Save Fingerprints"), CMD_DUMP_FINGERPRINTS);
	list_append(item->codes, cmd);
	list_append(list, item);

	read_hdd_savegames(userPath, list);
	read_psp_savegames(PSP_SAVES_PATH_HDD, list, SAVE_FLAG_HDD);

	// Flycast keeps its VMUs in its data folder, or in the config folder on older setups
	read_vmu_files(DCVMU_PATH_FLYCAST "data/", list, SAVE_FLAG_HDD);
	read_vmu_files(DCVMU_PATH_FLYCAST, list, SAVE_FLAG_HDD);

	return list;
}

/*
 * Function:		ReadOnlineList()
 * File:			saves.c
 * Project:			Apollo PS3
 * Description:		Downloads the entire gamelist file into a game_entry array
 * Arguments:
 *	gmc:			Set as the number of games read
 * Return:			Pointer to array of game_entry, null if failed
 */
static void _ReadOnlineListEx(const char* urlPath, uint16_t flag, list_t *list)
{
	save_entry_t *item;
	char path[256];

	int official = is_official_db(urlPath);

	// other databases (FTP, a LAN host, a custom URL) aren't cached: their own file
	snprintf(path, sizeof(path), APOLLO_LOCAL_CACHE "%04X_games.%s", flag, official ? "txt" : "url");

	if (official && file_exists(path) == SUCCESS)
	{
		struct stat stats;
		stat(path, &stats);
		// re-download if file is +1 day old
		if ((stats.st_mtime + ONLINE_CACHE_TIMEOUT) < time(NULL))
			http_download(urlPath, "games.txt", path, 0);
	}
	else
	{
		if (!http_download(urlPath, "games.txt", path, 0))
			return;
	}
	
	char *data = readTextFile(path);
	if (!data)
		return;
	
	for (char *ptr, *line = strtok(data, "\r\n"); line; line = strtok(NULL, "\r\n"))
	{
		// skip invalid lines
		if ((ptr = strchr(line, '=')) == NULL)
			continue;

		*ptr++ = 0;

		item = _createSaveEntry(flag | SAVE_FLAG_ONLINE, NULL, ptr);
		item->title_id = strdup(line);
		asprintf(&item->path, "%s%s/", urlPath, item->title_id);

		LOG("+ [%s] %s", item->title_id, item->name);
		list_append(list, item);
	}

	free(data);
}

/*
 * Platforms of the Online DB and FTP backup lists, in the order SELECT cycles
 * through them. Filter 0 shows them all, filter N only online_platforms[N-1].
 */
static const struct {
	uint16_t flag;
	const char* folder;
	const char* name;
} online_platforms[ONLINE_FILTER_COUNT - 1] = {
	{ SAVE_FLAG_PSV, "PSV/", "PSV" },  // Zip folder
	{ SAVE_FLAG_PSP, "PSP/", "PSP" },  // Zip folder
	{ SAVE_FLAG_PS1, "PS1/", "PS1" },  // Zip PSV
	{ SAVE_FLAG_DC,  "DC/",  "DC"  },  // Zip VMI/VMS
};

// The platform a filter shows, or NULL for all of them
const char * online_filter_name(int filter)
{
	return (filter > 0 && filter < ONLINE_FILTER_COUNT) ? online_platforms[filter - 1].name : NULL;
}

// Only the filtered platforms are downloaded
// A URL to show on screen: "ftp://user:pass@host/" without the user and password
const char* url_to_display(const char* url, char* buf, size_t size)
{
	const char *scheme = strstr(url, "://"), *at;

	if (!scheme || (at = strchr(scheme + 3, '@')) == NULL || (strchr(scheme + 3, '/') && strchr(scheme + 3, '/') < at))
		return url;

	snprintf(buf, size, "%.*s%s", (int)(scheme + 3 - url), url, at + 1);
	return buf;
}

list_t * ReadOnlineListFiltered(const char* urlPath, int filter)
{
	char url[256];
	list_t *list = list_alloc();

	for (int i = 0; i < ONLINE_FILTER_COUNT - 1; i++)
	{
		if (filter > 0 && filter != i + 1)
			continue;

		snprintf(url, sizeof(url), "%s%s", urlPath, online_platforms[i].folder);
		_ReadOnlineListEx(url, online_platforms[i].flag, list);
	}

	if (!list_count(list))
	{
		list_free(list);
		return NULL;
	}

	return list;
}

list_t * ReadOnlineList(const char* urlPath)
{
	list_t *list;

	if (apollo_config.online_filter >= ONLINE_FILTER_COUNT)
		apollo_config.online_filter = 0;

	list = ReadOnlineListFiltered(urlPath, apollo_config.online_filter);

	// A platform with nothing to show (e.g. DC on an FTP backup) would lock the
	// user out of the list, and out of SELECT to change it: show them all
	if (!list && apollo_config.online_filter)
	{
		LOG("No %s saves, showing all platforms", online_filter_name(apollo_config.online_filter));
		apollo_config.online_filter = 0;
		list = ReadOnlineListFiltered(urlPath, 0);
	}

	return list;
}

list_t * ReadVmcList(const char* userPath)
{
	char filePath[256];
	save_entry_t *item;
	code_entry_t *cmd;
	list_t *list;
	ps1mcData_t* mcdata;
	const char* devs[MAX_BACKUP_DEVICES];
	int devcount;

	if (!openMemoryCard(userPath, 0))
	{
		LOG("Error: no PS1 Memory Card detected! (%s)", userPath);
		return NULL;
	}

	mcdata = getMemoryCardData();
	if (!mcdata)
		return NULL;

	list = list_alloc();

	item = _createSaveEntry(SAVE_FLAG_PS1, CHAR_ICON_VMC " ", _("Memory Card Management"));
	item->type = FILE_TYPE_MENU;
	item->path = strdup(userPath);
	item->codes = list_alloc();
	//bulk management hack
	item->dir_name = malloc(sizeof(void**));
	((void**)item->dir_name)[0] = list;

	strncpy(filePath, userPath, sizeof(filePath));
	strrchr(filePath, '/')[0] = 0;
	item->title_id = strdup(strrchr(filePath, '/')+1);

	cmd = _createCmdCode(PATCH_COMMAND, CHAR_ICON_COPY " ", _("Export selected Saves to Backup Storage"), CMD_CODE_NULL);
	_createOptions(cmd, _("Copy Saves to Backup Storage"), CMD_EXP_SAVES_VMC);
	list_append(item->codes, cmd);
	cmd = _createCmdCode(PATCH_COMMAND, CHAR_ICON_COPY " ", _("Export all Saves to Backup Storage"), CMD_CODE_NULL);
	_createOptions(cmd, _("Copy Saves to Backup Storage"), CMD_EXP_ALL_SAVES_VMC);
	list_append(item->codes, cmd);
	add_vmp_commands(item);
	list_append(list, item);

	// one import entry per backup storage device
	devcount = get_backup_devices(devs);
	for (int i = 0; i < devcount; i++)
	{
		item = _createSaveEntry(SAVE_FLAG_PS1, CHAR_ICON_COPY " ", _("Import Saves to Virtual Card"));
		asprintf(&item->path, "%s:/data/", devs[i]);
		asprintf(&item->title_id, " %s:/", devs[i]);
		item->dir_name = strdup(userPath);
		item->type = FILE_TYPE_MENU;
		list_append(list, item);
	}

	for (int i = 0; i < PS1CARD_MAX_SLOTS; i++)
	{
		if (mcdata[i].saveType != PS1BLOCK_INITIAL)
			continue;

		LOG("Reading '%s'...", mcdata[i].saveName);

		char* tmp = sjis2utf8(mcdata[i].saveTitle);
		item = _createSaveEntry(SAVE_FLAG_PS1 | SAVE_FLAG_VMC, NULL, tmp);
		item->blocks = i;
		item->type = FILE_TYPE_PS1;
		item->dir_name = strdup(mcdata[i].saveName);
		item->title_id = strdup(mcdata[i].saveProdCode);
		asprintf(&item->path, "%s\n%s/", userPath, mcdata[i].saveName);
		free(tmp);

		if(strlen(item->title_id) == 10 && (item->title_id[4] == '-' || item->title_id[4] == 'P'))
			memmove(&item->title_id[4], &item->title_id[5], 6);

		LOG("[%s] F(%X) name '%s'", item->title_id, item->flags, item->name);
		list_append(list, item);
	}

	return list;
}

list_t * ReadVmuList(const char* userPath)
{
	save_entry_t *item;
	code_entry_t *cmd;
	list_t *list;
	dccard_file_t info;
	char *catalog;
	const char* devs[MAX_BACKUP_DEVICES];
	int devcount;

	if (!dccard_open(userPath))
	{
		LOG("Error: no VMU Memory Card detected! (%s)", userPath);
		return NULL;
	}

	list = list_alloc();

	item = _createSaveEntry(SAVE_FLAG_DC, CHAR_ICON_VMC " ", _("Memory Card Management"));
	item->type = FILE_TYPE_MENU;
	item->path = strdup(userPath);
	item->title_id = strdup("VMU");
	item->codes = list_alloc();
	//bulk management hack
	item->dir_name = malloc(sizeof(void**));
	((void**)item->dir_name)[0] = list;

	if (dccard_is_formatted())
	{
		cmd = _createCmdCode(PATCH_COMMAND, CHAR_ICON_COPY " ", _("Export selected Saves to Backup Storage"), CMD_CODE_NULL);
		_createOptions(cmd, _("Copy Saves to Backup Storage"), CMD_EXP_SAVES_VMC);
		list_append(item->codes, cmd);
		cmd = _createCmdCode(PATCH_COMMAND, CHAR_ICON_COPY " ", _("Export all Saves to Backup Storage"), CMD_CODE_NULL);
		_createOptions(cmd, _("Copy Saves to Backup Storage"), CMD_EXP_ALL_SAVES_VMC);
		list_append(item->codes, cmd);
	}

	cmd = _createCmdCode(PATCH_NULL, NULL, NULL, CMD_CODE_NULL);
	asprintf(&cmd->name, "----- " UTF8_CHAR_STAR " %s " UTF8_CHAR_STAR " -----", _("Virtual Memory Card"));
	list_append(item->codes, cmd);

	cmd = _createCmdCode(PATCH_COMMAND, CHAR_ICON_COPY " ", dccard_is_dcm() ? _("Export Memory Card to raw .BIN") : _("Export Memory Card to Nexus .DCM"), CMD_EXP_VMU_IMAGE);
	list_append(item->codes, cmd);
	list_append(list, item);

	if (!dccard_is_formatted())
		return list;

	// one import entry per backup storage device
	devcount = get_backup_devices(devs);
	for (int i = 0; i < devcount; i++)
	{
		item = _createSaveEntry(SAVE_FLAG_DC, CHAR_ICON_COPY " ", _("Import Saves to Virtual Card"));
		asprintf(&item->path, "%s:/data/", devs[i]);
		asprintf(&item->title_id, " %s:/", devs[i]);
		item->dir_name = strdup(userPath);
		item->type = FILE_TYPE_MENU;
		list_append(list, item);
	}

	catalog = readTextFile(APOLLO_DATA_PATH "dctitleid.txt");

	for (int i = 0; i < dccard_dir_count(); i++)
	{
		if (dccard_file_info(i, &info) != 1)
			continue;

		LOG("Reading '%s'...", info.ent.filename);

		char* tmp = sjis2utf8(info.desc_dc[0] ? info.desc_dc : (info.desc_vms[0] ? info.desc_vms : info.ent.filename));
		item = _createSaveEntry(SAVE_FLAG_DC | SAVE_FLAG_VMC, NULL, tmp);
		item->type = FILE_TYPE_DC;
		item->blocks = i;
		item->title_id = catalog ? get_dc_patch_id(catalog, info.ent.filename) : NULL;
		if (!item->title_id)
			item->title_id = strdup(info.ent.filename);
		item->dir_name = strdup(info.ent.filename);
		asprintf(&item->path, "%s\n%s", userPath, info.ent.filename);
		free(tmp);

		if (info.ent.copyprotect == VMU_COPY_PROTECTED)
			item->flags |= SAVE_FLAG_LOCKED;

		LOG("[%s] F(%X) name '%s'", item->title_id, item->flags, item->name);
		list_append(list, item);
	}

	free(catalog);

	return list;
}

static int sqlite_trophy_collate(void *foo, int ll, const void *l, int rl, const void *r)
{
    return 0;
}

list_t * ReadTrophyList(const char* userPath)
{
	char filePath[256];
	save_entry_t *item;
	code_entry_t *cmd;
	list_t *list;
	sqlite3 *db;
	sqlite3_stmt *res;
	const char* dev[] = {UMA0_PATH, IMC0_PATH, UX0_PATH};

	if ((db = open_sqlite_db(userPath)) == NULL)
		return NULL;

	list = list_alloc();

	item = _createSaveEntry(SAVE_FLAG_PSV, CHAR_ICON_COPY " ", _("Bulk Trophy Management"));
	item->type = FILE_TYPE_MENU;
	item->path = strdup(userPath);
	item->codes = list_alloc();
	//bulk management hack
	item->dir_name = malloc(sizeof(void**));
	((void**)item->dir_name)[0] = list;

	cmd = _createCmdCode(PATCH_COMMAND, CHAR_ICON_COPY " ", _("Backup selected Trophies to Backup Storage"), CMD_CODE_NULL);
	_createOptions(cmd, _("Copy Trophies to Backup Storage"), CMD_COPY_TROPHIES_USB);
	list_append(item->codes, cmd);
	cmd = _createCmdCode(PATCH_COMMAND, CHAR_ICON_COPY " ", _("Backup all Trophies to Backup Storage"), CMD_CODE_NULL);
	_createOptions(cmd, _("Copy Trophies to Backup Storage"), CMD_COPY_ALL_TROP_USB);
	list_append(item->codes, cmd);
	list_append(list, item);

	for (int i = 0; i < 3; i++)
	{
		snprintf(filePath, sizeof(filePath), "%s" TROPHIES_PATH_USB, dev[i]);
		if (i && dir_exists(filePath) != SUCCESS)
			continue;

		item = _createSaveEntry(SAVE_FLAG_PSV | SAVE_FLAG_TROPHY, CHAR_ICON_COPY " ", _("Import Trophies"));
		asprintf(&item->path, "%s" TROPHIES_PATH_USB, dev[i]);
		asprintf(&item->title_id, " %s", dev[i]);
		item->type = FILE_TYPE_MENU;
		list_append(list, item);
	}

	sqlite3_create_collation(db, "trophy_collator", SQLITE_UTF8, NULL, &sqlite_trophy_collate);
	int rc = sqlite3_prepare_v2(db, "SELECT id, npcommid, title FROM tbl_trophy_title WHERE status = 0", -1, &res, NULL);
	if (rc != SQLITE_OK)
	{
		LOG("Failed to fetch data: %s", sqlite3_errmsg(db));
		sqlite3_close(db);
		return NULL;
	}

	while (sqlite3_step(res) == SQLITE_ROW)
	{
		item = _createSaveEntry(SAVE_FLAG_PSV | SAVE_FLAG_TROPHY | SAVE_FLAG_HDD, NULL, (const char*) sqlite3_column_text(res, 2));
		item->blocks = sqlite3_column_int(res, 0);
		item->title_id = strdup((const char*) sqlite3_column_text(res, 1));
		asprintf(&item->path, TROPHY_PATH_HDD "data/%s/", apollo_config.user_id, item->title_id);
		item->type = FILE_TYPE_TRP;

		LOG("[%s] F(%X) name '%s'", item->title_id, item->flags, item->name);
		list_append(list, item);
	}

	sqlite3_finalize(res);
	sqlite3_close(db);

	return list;
}

int get_save_details(const save_entry_t* save, char **details)
{
	char sfoPath[256];
	sqlite3 *db;
	sqlite3_stmt *res;
	sdslot_dat_t* sdslot;
	size_t size;

	if (save->type == FILE_TYPE_PS1)
	{
		asprintf(details, "%s\n----- PS1 Save -----\n"
			"Game: %s\n"
			"Title ID: %s\n"
			"Folder: %s\n",
			save->path,
			save->name,
			save->title_id,
			save->dir_name);
		return 1;
	}

	if (save->type == FILE_TYPE_DC)
	{
		dccard_file_t info;

		if (!dccard_file_info(save->blocks, &info))
			return 0;

		char* desc_vms = sjis2utf8(info.desc_vms);
		char* desc_dc = sjis2utf8(info.desc_dc);
		asprintf(details, "%s\n----- Dreamcast VMU Save -----\n"
			"Game: %s\n"
			"VMU Title: %s\n"
			"File: %s\n"
			"Type: %s%s\n"
			"Size: %d blocks\n"
			"Date: %02x%02x-%02x-%02x %02x:%02x:%02x\n",
			save->path,
			desc_dc,
			desc_vms,
			info.ent.filename,
			(info.ent.filetype == VMU_FILE_GAME) ? "Game" : "Data",
			(info.ent.copyprotect == VMU_COPY_PROTECTED) ? " (Copy Protected)" : "",
			info.ent.filesize,
			info.ent.timestamp.cent, info.ent.timestamp.year, info.ent.timestamp.month, info.ent.timestamp.day,
			info.ent.timestamp.hour, info.ent.timestamp.min, info.ent.timestamp.sec);
		free(desc_vms);
		free(desc_dc);
		return 1;
	}

	if (save->type == FILE_TYPE_VMC)
	{
		asprintf(details, "%s\n----- Virtual Memory Card -----\n"
			"Game: %s\n"
			"Type: %s\n"
			"Folder: %s\n",
			save->path,
			save->name,
			save->title_id,
			save->dir_name);
		return 1;
	}

	if (save->flags & SAVE_FLAG_ONLINE)
	{
		char url[256];

		asprintf(details, "%s\n----- Online Database -----\n"
			"Game: %s\n"
			"Title ID: %s\n",
			url_to_display(save->path, url, sizeof(url)),
			save->name,
			save->title_id);
		return 1;
	}

	if (save->flags & SAVE_FLAG_PSP || save->flags & SAVE_FLAG_PS1)
	{
		snprintf(sfoPath, sizeof(sfoPath), "%sPARAM.SFO", save->path);
		LOG("Save Details :: Reading %s...", sfoPath);

		sfo_context_t* sfo = sfo_alloc();
		if (sfo_read(sfo, sfoPath) < 0) {
			LOG("Unable to read from '%s'", sfoPath);
			sfo_free(sfo);
			return 0;
		}

		asprintf(details, "%s\n----- PSP Save -----\n"
			"Game: %s\n"
			"Title ID: %s\n"
			"Folder: %s\n"
			"Title: %s\n"
			"Details: %s\n",
			save->path,
			save->name,
			save->title_id,
			save->dir_name,
			(char*)sfo_get_param_value(sfo, "SAVEDATA_TITLE"),
			(char*)sfo_get_param_value(sfo, "SAVEDATA_DETAIL"));

		sfo_free(sfo);
		return 1;
	}

	if (!(save->flags & SAVE_FLAG_PSV))
	{
		asprintf(details, "%s\n\nTitle: %s\n", save->path, save->name);
		return 1;
	}

	if (save->flags & SAVE_FLAG_TROPHY)
	{
		snprintf(sfoPath, sizeof(sfoPath), TROPHY_PATH_HDD "db/trophy_local.db", apollo_config.user_id);
		if ((db = open_sqlite_db(sfoPath)) == NULL)
			return 0;

		char* query = sqlite3_mprintf("SELECT id, description, trophy_num, unlocked_trophy_num, progress,"
			"platinum_num, unlocked_platinum_num, gold_num, unlocked_gold_num, silver_num, unlocked_silver_num,"
			"bronze_num, unlocked_bronze_num FROM tbl_trophy_title WHERE id = %d", save->blocks);

		if (sqlite3_prepare_v2(db, query, -1, &res, NULL) != SQLITE_OK || sqlite3_step(res) != SQLITE_ROW)
		{
			LOG("Failed to fetch data: %s", sqlite3_errmsg(db));
			sqlite3_free(query);
			sqlite3_close(db);
			return 0;
		}

		asprintf(details, "Trophy-Set Details\n\n"
			"Title: %s\n"
			"Description: %s\n"
			"NP Comm ID: %s\n"
			"Progress: %d/%d - %d%%\n"
			"%c Platinum: %d/%d\n"
			"%c Gold: %d/%d\n"
			"%c Silver: %d/%d\n"
			"%c Bronze: %d/%d\n",
			save->name, sqlite3_column_text(res, 1), save->title_id,
			sqlite3_column_int(res, 3), sqlite3_column_int(res, 2), sqlite3_column_int(res, 4),
			CHAR_TRP_PLATINUM, sqlite3_column_int(res, 6), sqlite3_column_int(res, 5),
			CHAR_TRP_GOLD, sqlite3_column_int(res, 8), sqlite3_column_int(res, 7),
			CHAR_TRP_SILVER, sqlite3_column_int(res, 10), sqlite3_column_int(res, 9),
			CHAR_TRP_BRONZE, sqlite3_column_int(res, 12), sqlite3_column_int(res, 11));

		sqlite3_free(query);
		sqlite3_finalize(res);
		sqlite3_close(db);

		return 1;
	}

	if(save->flags & SAVE_FLAG_LOCKED)
	{
		asprintf(details, "%s\n\n"
			"Title ID: %s\n"
			"Dir Name: %s\n"
			"Blocks: %d\n"
			"Account ID: %.16s\n",
			save->path,
			save->title_id,
			save->dir_name,
			save->blocks,
			save->path + 23);

		return 1;
	}

	if(save->flags & SAVE_FLAG_HDD)
		vita_SaveMount(save);

	snprintf(sfoPath, sizeof(sfoPath), "%ssce_sys/param.sfo", save->path);
	LOG("Save Details :: Reading %s...", sfoPath);

	sfo_context_t* sfo = sfo_alloc();
	if (sfo_read(sfo, sfoPath) < 0) {
		LOG("Unable to read from '%s'", sfoPath);
		sfo_free(sfo);
		return 0;
	}

	strcpy(strrchr(sfoPath, '/'), "/sdslot.dat");
	LOG("Save Details :: Reading %s...", sfoPath);
	if (read_buffer(sfoPath, (uint8_t**) &sdslot, &size) != SUCCESS) {
		LOG("Unable to read from '%s'", sfoPath);
		sfo_free(sfo);
		return 0;
	}

	if (sdslot->header.magic == 0x4C534453)
		memcpy(sfoPath, sdslot->header.active_slots, sizeof(sfoPath));
	else
		memset(sfoPath, 0, sizeof(sfoPath));

	char* out = *details = (char*) sdslot;
	uint64_t* account_id = (uint64_t*) sfo_get_param_value(sfo, "ACCOUNT_ID");

	out += sprintf(out, "%s\n----- Save -----\n"
		"Title: %s\n"
		"Title ID: %s\n"
		"Dir Name: %s\n"
		"Account ID: %016llx\n",
		save->path, save->name,
		save->title_id,
		save->dir_name,
		*account_id);

	for (int i = 0; (i < 256) && sfoPath[i]; i++)
	{
		out += sprintf(out, "----- Slot %03d -----\n"
			"Date: %d/%02d/%02d %02d:%02d:%02d\n"
			"Title: %s\n"
			"Subtitle: %s\n"
			"Details: %s\n",
			(i+1), sdslot->slots[i].year, sdslot->slots[i].month, sdslot->slots[i].day,
			sdslot->slots[i].hour, sdslot->slots[i].min, sdslot->slots[i].sec,
			sdslot->slots[i].title,
			sdslot->slots[i].subtitle,
			sdslot->slots[i].description);
	}

	if(save->flags & SAVE_FLAG_HDD)
		vita_SaveUmount();

	sfo_free(sfo);
	return 1;
}
