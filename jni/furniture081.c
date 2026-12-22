/*
 * Muebles nativos para Minecraft PE 0.8.1 + BlockLauncher 1.6.11
 * Port nativo completo basado en MrCrayfish's Furniture Mod PE.
 *
 * Incluye:
 *  - Rotacion automatica al colocar (setPlacedBy en vtable de Tile)
 *  - Union dinamica de mesas, mesas de centro, sofas (esquinas) y setos
 *  - Multiples texturas por mueble via TileRenderer::forcedTexture
 *  - 5 colores de sofa + muebles adicionales (IDs 200 a 219)
 *  - Registro automatico en el inventario de Creativo (Inventory::setupDefault)
 *
 * Etiqueta de log: FurniturePE081  (adb logcat -s FurniturePE081)
 */
#include <dlfcn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <android/log.h>

#define TAG "FurniturePE081"
#define LOG(...) __android_log_print(ANDROID_LOG_INFO, TAG, __VA_ARGS__)
#define EXPORT __attribute__((visibility("default")))

/* ------------------------------------------------------------------ */
/* Estructuras internas de MCPE 0.8.1 (ARMv7)                          */
/* ------------------------------------------------------------------ */
typedef struct {
	float u0, v0, u1, v1;
	int texW, texH;
} TexUV;

typedef struct {
	float x1, y1, z1, x2, y2, z2;
} Box;

/* Direcciones relativas usadas por MrCrayfish */
enum { DIR_UP = 0, DIR_DOWN = 1, DIR_LEFT = 2, DIR_RIGHT = 3 };

/* Tipos de renderizado dinamico */
enum {
	R_CHAIR = 1,
	R_TABLE,
	R_COFFEE,
	R_CABINET,
	R_BEDSIDE,
	R_COUCH,
	R_LAMP,
	R_OVEN,
	R_OVEN_TOP,
	R_HEDGE
};

typedef struct {
	int id;
	const char* desc;
	const char* name;
	int baseTileId;         /* bloque vanilla base para icono/textura */
	int baseTileData;       /* metadata del bloque vanilla (ej. color lana) */
	int material;           /* 0 madera, 1 piedra, 2 tela, 3 metal */
	float light;
	int renderType;
	Box bounds;
	void* tile;
} Furn;

static Furn furn[] = {
	{200, "furn_table_wood",    "Mesa de madera",           5,   0, 0, 0.0f, R_TABLE,    {0,0,0,1,1,1}, NULL},
	{201, "furn_table_stone",   "Mesa de piedra",           4,   0, 1, 0.0f, R_TABLE,    {0,0,0,1,1,1}, NULL},
	{202, "furn_chair_wood",    "Silla de madera",          5,   0, 0, 0.0f, R_CHAIR,    {0.1f,0,0.1f,0.9f,1.2f,0.9f}, NULL},
	{203, "furn_chair_stone",   "Silla de piedra",          4,   0, 1, 0.0f, R_CHAIR,    {0.1f,0,0.1f,0.9f,1.2f,0.9f}, NULL},
	{204, "furn_coffee_wood",   "Mesa de centro de madera", 5,   0, 0, 0.0f, R_COFFEE,   {0,0,0,1,0.5f,1}, NULL},
	{205, "furn_coffee_stone",  "Mesa de centro de piedra", 4,   0, 1, 0.0f, R_COFFEE,   {0,0,0,1,0.5f,1}, NULL},
	{206, "furn_cabinet",       "Armario",                  5,   2, 0, 0.0f, R_CABINET,  {0,0,0,1,1,1}, NULL},
	{207, "furn_sofa_white",    "Sofa blanco",              35,  0, 2, 0.0f, R_COUCH,    {0,0,0,1,1.2f,1}, NULL},
	{208, "furn_sofa_green",    "Sofa verde",               35, 13, 2, 0.0f, R_COUCH,    {0,0,0,1,1.2f,1}, NULL},
	{209, "furn_sofa_brown",    "Sofa cafe",                35, 12, 2, 0.0f, R_COUCH,    {0,0,0,1,1.2f,1}, NULL},
	{210, "furn_sofa_red",      "Sofa rojo",                35, 14, 2, 0.0f, R_COUCH,    {0,0,0,1,1.2f,1}, NULL},
	{211, "furn_sofa_black",    "Sofa negro",               35, 15, 2, 0.0f, R_COUCH,    {0,0,0,1,1.2f,1}, NULL},
	{212, "furn_lamp",          "Lampara",                  35,  0, 0, 1.0f, R_LAMP,     {0.1f,0,0.1f,0.9f,0.9f,0.9f}, NULL},
	{213, "furn_oven",          "Horno",                    42,  0, 3, 0.0f, R_OVEN,     {0,0,0,1,1,1}, NULL},
	{214, "furn_oven_top",      "Campana extractora",       42,  0, 3, 0.8f, R_OVEN_TOP, {0,0,0,1,1,1}, NULL},
	{215, "furn_bedside",       "Mesita de noche",          5,   2, 0, 0.0f, R_BEDSIDE,  {0,0,0,1,1,1}, NULL},
	{216, "furn_hedge_oak",     "Seto de roble",            18,  0, 0, 0.0f, R_HEDGE,    {0.1875f,0,0.1875f,0.8125f,1,0.8125f}, NULL},
	{217, "furn_hedge_spruce",  "Seto de abeto",            18,  1, 0, 0.0f, R_HEDGE,    {0.1875f,0,0.1875f,0.8125f,1,0.8125f}, NULL},
	{218, "furn_hedge_birch",   "Seto de abedul",           18,  2, 0, 0.0f, R_HEDGE,    {0.1875f,0,0.1875f,0.8125f,1,0.8125f}, NULL},
	{219, "furn_hedge_jungle",  "Seto de jungla",           18,  3, 0, 0.0f, R_HEDGE,    {0.1875f,0,0.1875f,0.8125f,1,0.8125f}, NULL}
};
#define NFURN ((int)(sizeof(furn) / sizeof(furn[0])))

/* ------------------------------------------------------------------ */
/* std::string COW de libstdc++ (GCC < 5)                              */
/* ------------------------------------------------------------------ */
typedef struct { unsigned length; unsigned capacity; int refcount; char data[96]; } FakeRep;

static char* make_str(const char* s) {
	FakeRep* r = (FakeRep*)calloc(1, sizeof(FakeRep));
	size_t n = strlen(s);
	if (n > 90) n = 90;
	r->length = (unsigned)n;
	r->capacity = (unsigned)n;
	r->refcount = 0x3fffffff;
	memcpy(r->data, s, n);
	return r->data;
}

/* ------------------------------------------------------------------ */
/* Punteros a funciones y variables globales de libminecraftpe.so      */
/* ------------------------------------------------------------------ */
typedef void*  (*F_TileCtorStr)(void* self, int id, char** name, void* material);
typedef void*  (*F_TileItemCtor)(void* self, int id);
typedef void*  (*F_SetFloat)(void* self, float v);
typedef void*  (*F_SetInt)(void* self, int v);
typedef void*  (*F_SetPtr)(void* self, const void* p);
typedef void*  (*F_SetShape)(void* self, float, float, float, float, float, float);
typedef int    (*F_Tess)(void* self, void* tile, int x, int y, int z);
typedef void   (*F_Init)(void* a, void* b);
typedef void   (*F_I18n)(char** ret, char** key);
typedef void   (*F_Hook)(void* target, void* replacement, void** original);
typedef void   (*F_SetPlacedBy)(void* self, void* level, int x, int y, int z, void* mob);
typedef int    (*F_GetTile)(void* level, int x, int y, int z);
typedef int    (*F_GetData)(void* level, int x, int y, int z);
typedef int    (*F_SetData)(void* level, int x, int y, int z, int data, int flags);
typedef TexUV* (*F_GetTex)(TexUV* ret, void* tile, int side, int data);
typedef void   (*F_InvSetup)(void* self);
typedef void*  (*F_ItemInstCtor)(void* self, int id, int count, int aux);
typedef int    (*F_AddItem)(void* container, void* itemInst);

static void* hMc = NULL;
static F_TileCtorStr   tileCtorStr;
static F_TileItemCtor  tileItemCtor;
static F_SetFloat      tileSetDestroyTime, tileSetLightEmission;
static F_SetInt        tileSetLightBlock;
static F_SetPtr        tileSetSound, tileSetDescId;
static F_SetShape      tileSetShape;
static F_Tess          tessBlock;
static F_Tess          origTessInWorld;
static F_Init          origInitTiles, origInitItems;
static F_I18n          origI18nGet;
static F_SetPlacedBy   origSetPlacedBy;
static F_GetTile       levelGetTile;
static F_GetData       levelGetData;
static F_SetData       levelSetData;
static F_GetTex        tileGetTexture;
static F_InvSetup      origInvSetupDefault;
static F_ItemInstCtor  itemInstCtor;
static F_AddItem       fillingAddItem;

static void**          arrTiles;
static void**          arrItems;
static unsigned char*  arrSolid;
static unsigned char*  arrTranslucent;
static void* matWood; static void* matStone; static void* matCloth; static void* matMetal;
static void* sndWood; static void* sndStone; static void* sndCloth; static void* sndMetal;

static int tilesDone = 0;
static int initDone = 0;
static void* customVtable = NULL;

static void* sym(const char* name) {
	void* p = dlsym(hMc, name);
	if (!p) LOG("FALTA simbolo: %s", name);
	return p;
}

static Furn* find_furn_by_tile(void* tile) {
	int i;
	for (i = 0; i < NFURN; i++) {
		if (furn[i].tile == tile) return &furn[i];
	}
	return NULL;
}

static int calc_rot(float yaw) {
	float v = (yaw * 4.0f / 360.0f) + 0.5f;
	int i = (int)v;
	if (v < (float)i) i--;
	return i & 3;
}

/* ------------------------------------------------------------------ */
/* Helpers de Texturas y Rotacion                                      */
/* ------------------------------------------------------------------ */
static TexUV get_vanilla_uv(int blockId, int data, int side) {
	TexUV uv;
	memset(&uv, 0, sizeof(uv));
	if (tileGetTexture && arrTiles && blockId >= 0 && blockId < 256 && arrTiles[blockId]) {
		tileGetTexture(&uv, arrTiles[blockId], side, data);
	}
	return uv;
}

/* Hook para que el icono en mano/inventario use la textura real del bloque base */
static TexUV* hook_tileGetTexture(TexUV* ret, void* tile, int side, int data) {
	Furn* f = find_furn_by_tile(tile);
	if (f && arrTiles[f->baseTileId]) {
		return tileGetTexture(ret, arrTiles[f->baseTileId], side, f->baseTileData);
	}
	return tileGetTexture(ret, tile, side, data);
}

/*
 * Dibuja una sub-caja rotada segun metadata (0..3) y con textura especifica.
 * En TileRenderer de MCPE 0.8.1 (ARMv7):
 *   offset 0x00: LevelSource* level
 *   offset 0x04: TextureUVCoordinateSet forcedTexture (24 bytes)
 */
static void render_part(void* renderer, void* tile, int x, int y, int z,
                        int texTileId, int texData,
                        float x1, float y1, float z1,
                        float x2, float y2, float z2,
                        int meta, int useMeta) {
	TexUV uv = get_vanilla_uv(texTileId, texData, 0);
	TexUV* forced = (TexUV*)((char*)renderer + 4);
	TexUV saved = *forced;

	if (useMeta) {
		float t1, t2, t3, t4;
		switch (meta & 3) {
			case 1:
				t1 = x1; t2 = z1;
				x1 = 1.0f - x2; z1 = 1.0f - z2;
				x2 = 1.0f - t1; z2 = 1.0f - t2;
				break;
			case 2:
				t1 = x1;
				x1 = z1;
				z1 = 1.0f - x2;
				x2 = z2;
				z2 = 1.0f - t1;
				break;
			case 0:
				t1 = x1; t2 = z1; t3 = x2; t4 = z2;
				x1 = 1.0f - t4; z1 = t1;
				x2 = 1.0f - t2; z2 = t3;
				break;
			default: /* 3 = sin cambio */
				break;
		}
	}

	*forced = uv;
	tileSetShape(tile, x1, y1, z1, x2, y2, z2);
	tessBlock(renderer, tile, x, y, z);
	*forced = saved;
}

/* ------------------------------------------------------------------ */
/* Helpers de vecindad para Sofas y Setos                              */
/* ------------------------------------------------------------------ */
static int is_couch_id(int id) {
	return (id >= 207 && id <= 211);
}

static int is_hedge_id(int id) {
	return (id >= 216 && id <= 219);
}

static int get_rel_tile(void* level, int x, int y, int z, int meta, int dir) {
	switch (dir) {
		case DIR_UP:
			if (meta == 3) return levelGetTile(level, x + 1, y, z);
			if (meta == 1) return levelGetTile(level, x - 1, y, z);
			if (meta == 2) return levelGetTile(level, x, y, z - 1);
			if (meta == 0) return levelGetTile(level, x, y, z + 1);
			break;
		case DIR_DOWN:
			if (meta == 3) return levelGetTile(level, x - 1, y, z);
			if (meta == 1) return levelGetTile(level, x + 1, y, z);
			if (meta == 2) return levelGetTile(level, x, y, z + 1);
			if (meta == 0) return levelGetTile(level, x, y, z - 1);
			break;
		case DIR_LEFT:
			if (meta == 2) return levelGetTile(level, x - 1, y, z);
			if (meta == 0) return levelGetTile(level, x + 1, y, z);
			if (meta == 3) return levelGetTile(level, x, y, z - 1);
			if (meta == 1) return levelGetTile(level, x, y, z + 1);
			break;
		case DIR_RIGHT:
			if (meta == 2) return levelGetTile(level, x + 1, y, z);
			if (meta == 0) return levelGetTile(level, x - 1, y, z);
			if (meta == 3) return levelGetTile(level, x, y, z + 1);
			if (meta == 1) return levelGetTile(level, x, y, z - 1);
			break;
	}
	return 0;
}

static int get_rel_data(void* level, int x, int y, int z, int meta, int dir) {
	switch (dir) {
		case DIR_UP:
			if (meta == 3) return levelGetData(level, x + 1, y, z) & 3;
			if (meta == 1) return levelGetData(level, x - 1, y, z) & 3;
			if (meta == 2) return levelGetData(level, x, y, z - 1) & 3;
			if (meta == 0) return levelGetData(level, x, y, z + 1) & 3;
			break;
		case DIR_DOWN:
			if (meta == 3) return levelGetData(level, x - 1, y, z) & 3;
			if (meta == 1) return levelGetData(level, x + 1, y, z) & 3;
			if (meta == 2) return levelGetData(level, x, y, z + 1) & 3;
			if (meta == 0) return levelGetData(level, x, y, z - 1) & 3;
			break;
		case DIR_LEFT:
			if (meta == 2) return levelGetData(level, x - 1, y, z) & 3;
			if (meta == 0) return levelGetData(level, x + 1, y, z) & 3;
			if (meta == 3) return levelGetData(level, x, y, z - 1) & 3;
			if (meta == 1) return levelGetData(level, x, y, z + 1) & 3;
			break;
		case DIR_RIGHT:
			if (meta == 2) return levelGetData(level, x + 1, y, z) & 3;
			if (meta == 0) return levelGetData(level, x - 1, y, z) & 3;
			if (meta == 3) return levelGetData(level, x, y, z + 1) & 3;
			if (meta == 1) return levelGetData(level, x, y, z - 1) & 3;
			break;
	}
	return 0;
}

static int get_rel_rotation(void* level, int x, int y, int z, int meta, int dir) {
	int bm = get_rel_data(level, x, y, z, meta, dir);
	if (meta == 3) {
		if (bm == 3) return DIR_DOWN;
		if (bm == 1) return DIR_UP;
		if (bm == 2) return DIR_RIGHT;
		if (bm == 0) return DIR_LEFT;
	} else if (meta == 1) {
		if (bm == 3) return DIR_UP;
		if (bm == 1) return DIR_DOWN;
		if (bm == 2) return DIR_LEFT;
		if (bm == 0) return DIR_RIGHT;
	} else if (meta == 2) {
		if (bm == 3) return DIR_LEFT;
		if (bm == 1) return DIR_RIGHT;
		if (bm == 2) return DIR_DOWN;
		if (bm == 0) return DIR_UP;
	} else if (meta == 0) {
		if (bm == 3) return DIR_RIGHT;
		if (bm == 1) return DIR_LEFT;
		if (bm == 2) return DIR_UP;
		if (bm == 0) return DIR_DOWN;
	}
	return 0;
}

/* ------------------------------------------------------------------ */
/* Renderizado de cada mueble (portado de MrCrayfish)                  */
/* ------------------------------------------------------------------ */
static void render_furniture(void* renderer, Furn* f, int x, int y, int z) {
	void* level = *(void**)renderer;
	void* tile = f->tile;
	int meta = levelGetData(level, x, y, z) & 3;
	int tid = f->baseTileId;
	int tdat = f->baseTileData;

	switch (f->renderType) {
		case R_CHAIR: {
			int legTex = (f->id == 203) ? 4 : 17; /* piedra o tronco */
			render_part(renderer, tile, x, y, z, legTex, 0, 0.1f, 0.0f, 0.1f, 0.2f, 0.5f, 0.2f, meta, 0);
			render_part(renderer, tile, x, y, z, legTex, 0, 0.8f, 0.0f, 0.8f, 0.9f, 0.5f, 0.9f, meta, 0);
			render_part(renderer, tile, x, y, z, legTex, 0, 0.8f, 0.0f, 0.1f, 0.9f, 0.5f, 0.2f, meta, 0);
			render_part(renderer, tile, x, y, z, legTex, 0, 0.1f, 0.0f, 0.8f, 0.2f, 0.5f, 0.9f, meta, 0);
			render_part(renderer, tile, x, y, z, tid, tdat, 0.1f, 0.5f, 0.1f, 0.9f, 0.6f, 0.9f, meta, 0);
			render_part(renderer, tile, x, y, z, tid, tdat, 0.8f, 0.6f, 0.1f, 0.9f, 1.2f, 0.9f, meta, 1);
			break;
		}
		case R_TABLE: {
			int t1 = levelGetTile(level, x + 1, y, z);
			int t2 = levelGetTile(level, x - 1, y, z);
			int t3 = levelGetTile(level, x, y, z - 1);
			int t4 = levelGetTile(level, x, y, z + 1);
			int fwd   = (t1 == 200 || t1 == 201);
			int back  = (t2 == 200 || t2 == 201);
			int left  = (t3 == 200 || t3 == 201);
			int right = (t4 == 200 || t4 == 201);
			int legTex = (f->id == 201) ? 4 : 17;

			if (fwd && right && !left && !back)
				render_part(renderer, tile, x, y, z, legTex, 0, 0.175f, 0.0f, 0.175f, 0.425f, 0.9f, 0.425f, meta, 0);
			if (fwd && !right && left && !back)
				render_part(renderer, tile, x, y, z, legTex, 0, 0.175f, 0.0f, 0.575f, 0.425f, 0.9f, 0.825f, meta, 0);
			if (!fwd && right && !left && back)
				render_part(renderer, tile, x, y, z, legTex, 0, 0.575f, 0.0f, 0.175f, 0.825f, 0.9f, 0.425f, meta, 0);
			if (!fwd && !right && left && back)
				render_part(renderer, tile, x, y, z, legTex, 0, 0.575f, 0.0f, 0.575f, 0.825f, 0.9f, 0.825f, meta, 0);
			if (fwd && !right && !left && !back)
				render_part(renderer, tile, x, y, z, legTex, 0, 0.175f, 0.0f, 0.375f, 0.425f, 0.9f, 0.625f, meta, 0);
			if (!fwd && right && !left && !back)
				render_part(renderer, tile, x, y, z, legTex, 0, 0.375f, 0.0f, 0.175f, 0.625f, 0.9f, 0.425f, meta, 0);
			if (!fwd && !right && left && !back)
				render_part(renderer, tile, x, y, z, legTex, 0, 0.375f, 0.0f, 0.575f, 0.625f, 0.9f, 0.825f, meta, 0);
			if (!fwd && !right && !left && back)
				render_part(renderer, tile, x, y, z, legTex, 0, 0.575f, 0.0f, 0.375f, 0.825f, 0.9f, 0.625f, meta, 0);
			if (!fwd && !right && !left && !back)
				render_part(renderer, tile, x, y, z, legTex, 0, 0.375f, 0.0f, 0.375f, 0.625f, 0.9f, 0.625f, meta, 0);

			/* Tablero */
			render_part(renderer, tile, x, y, z, tid, tdat, 0.0f, 0.9f, 0.0f, 1.0f, 1.0f, 1.0f, meta, 0);
			break;
		}
		case R_COFFEE: {
			int t1 = levelGetTile(level, x + 1, y, z);
			int t2 = levelGetTile(level, x - 1, y, z);
			int t3 = levelGetTile(level, x, y, z - 1);
			int t4 = levelGetTile(level, x, y, z + 1);
			int fwd   = (t1 == 204 || t1 == 205);
			int back  = (t2 == 204 || t2 == 205);
			int left  = (t3 == 204 || t3 == 205);
			int right = (t4 == 204 || t4 == 205);
			int legTex = (f->id == 205) ? 4 : 17;

			render_part(renderer, tile, x, y, z, tid, tdat, 0.0f, 0.4f, 0.0f, 1.0f, 0.5f, 1.0f, meta, 0);
			if (!back) {
				if (!left)  render_part(renderer, tile, x, y, z, legTex, 0, 0.0f, 0.0f, 0.0f, 0.1f, 0.4f, 0.1f, meta, 0);
				if (!right) render_part(renderer, tile, x, y, z, legTex, 0, 0.0f, 0.0f, 0.9f, 0.1f, 0.4f, 1.0f, meta, 0);
			}
			if (!fwd) {
				if (!left)  render_part(renderer, tile, x, y, z, legTex, 0, 0.9f, 0.0f, 0.0f, 1.0f, 0.4f, 0.1f, meta, 0);
				if (!right) render_part(renderer, tile, x, y, z, legTex, 0, 0.9f, 0.0f, 0.9f, 1.0f, 0.4f, 1.0f, meta, 0);
			}
			break;
		}
		case R_CABINET:
		case R_BEDSIDE: {
			/* Puerta (abeto = 5:1), manija (hierro = 42), cuerpo (abedul = 5:2) */
			render_part(renderer, tile, x, y, z, 5, 1, -0.0625f, 0.0625f, 0.0625f, 0.5f, 0.9375f, 0.9375f, meta, 1);
			render_part(renderer, tile, x, y, z, 42, 0, -0.1f, 0.375f, 0.125f, 0.0f, 0.75f, 0.1875f, meta, 1);
			render_part(renderer, tile, x, y, z, 42, 0, -0.1f, 0.6875f, 0.1875f, 0.0f, 0.75f, 0.25f, meta, 1);
			render_part(renderer, tile, x, y, z, 42, 0, -0.1f, 0.375f, 0.1875f, 0.0f, 0.4375f, 0.25f, meta, 1);
			render_part(renderer, tile, x, y, z, 5, 2, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f, meta, 0);
			break;
		}
		case R_COUCH: {
			int downTile = get_rel_tile(level, x, y, z, meta, DIR_DOWN);
			int leftTile = get_rel_tile(level, x, y, z, meta, DIR_LEFT);
			int rightTile = get_rel_tile(level, x, y, z, meta, DIR_RIGHT);
			int corner = 0;

			if (is_couch_id(downTile)) {
				int rot = get_rel_rotation(level, x, y, z, meta, DIR_DOWN);
				if (rot == DIR_RIGHT) {
					render_part(renderer, tile, x, y, z, tid, tdat, 0.0f, 0.6f, 0.0f, 0.75f, 1.2f, 0.25f, meta, 1);
					corner = 1;
				} else if (rot == DIR_LEFT) {
					render_part(renderer, tile, x, y, z, tid, tdat, 0.0f, 0.6f, 0.75f, 0.75f, 1.2f, 1.0f, meta, 1);
					corner = 1;
				}
			}
			if (!corner) {
				if (leftTile == 0)
					render_part(renderer, tile, x, y, z, tid, tdat, -0.001f, 0.5f, -0.2f, 1.001f, 0.9f, 0.05f, meta, 1);
				if (rightTile == 0)
					render_part(renderer, tile, x, y, z, tid, tdat, -0.001f, 0.5f, 0.95f, 1.001f, 0.9f, 1.2f, meta, 1);
			}
			/* Respaldo y asiento */
			render_part(renderer, tile, x, y, z, tid, tdat, 0.75f, 0.6f, 0.0f, 1.0f, 1.2f, 1.0f, meta, 1);
			render_part(renderer, tile, x, y, z, tid, tdat, 0.0f, 0.0f, 0.0f, 1.0f, 0.6f, 1.0f, meta, 0);
			break;
		}
		case R_LAMP: {
			/* Pantalla (cuarzo = 155), base (lana blanca = 35:0) */
			render_part(renderer, tile, x, y, z, 155, 0, 0.3f, 0.85f, 0.3f, 0.7f, 0.90f, 0.7f, meta, 0);
			render_part(renderer, tile, x, y, z, 155, 0, 0.2f, 0.80f, 0.2f, 0.8f, 0.85f, 0.8f, meta, 0);
			render_part(renderer, tile, x, y, z, 155, 0, 0.15f, 0.70f, 0.15f, 0.85f, 0.80f, 0.85f, meta, 0);
			render_part(renderer, tile, x, y, z, 155, 0, 0.1f, 0.50f, 0.1f, 0.9f, 0.70f, 0.9f, meta, 0);
			render_part(renderer, tile, x, y, z, 35, 0, 0.45f, 0.0f, 0.45f, 0.55f, 0.60f, 0.55f, meta, 0);
			render_part(renderer, tile, x, y, z, 35, 0, 0.25f, 0.0f, 0.25f, 0.75f, 0.3125f, 0.75f, meta, 0);
			break;
		}
		case R_OVEN: {
			/* Base cuarzo (155), hornillas obsidiana (49), respaldo cuarzo (155), puerta piedra (1) */
			render_part(renderer, tile, x, y, z, 155, 0, 0.0625f, 0.0f, 0.0625f, 0.9375f, 1.0f, 0.9375f, meta, 0);
			render_part(renderer, tile, x, y, z, 49, 0, 0.1875f, 0.5f, 0.1875f, 0.4325f, 1.0625f, 0.4375f, meta, 0);
			render_part(renderer, tile, x, y, z, 49, 0, 0.1875f, 0.5f, 0.5625f, 0.4325f, 1.0625f, 0.8125f, meta, 0);
			render_part(renderer, tile, x, y, z, 49, 0, 0.5625f, 0.5f, 0.1875f, 0.8125f, 1.0625f, 0.4375f, meta, 0);
			render_part(renderer, tile, x, y, z, 49, 0, 0.5625f, 0.5f, 0.5625f, 0.8125f, 1.0625f, 0.8125f, meta, 0);
			render_part(renderer, tile, x, y, z, 155, 0, 0.875f, 0.0f, 0.0624f, 1.0f, 1.1875f, 0.9376f, meta, 1);
			render_part(renderer, tile, x, y, z, 1, 0, 0.0f, 0.2f, 0.2f, 0.0625f, 0.8125f, 0.8f, meta, 1);
			break;
		}
		case R_OVEN_TOP: {
			render_part(renderer, tile, x, y, z, 44, 0, 0.0f, 0.025f, 0.0f, 1.0f, 0.2f, 1.0f, meta, 0);
			render_part(renderer, tile, x, y, z, 1, 0, 0.0f, 0.2f, 0.0f, 1.0f, 0.25f, 1.0f, meta, 0);
			render_part(renderer, tile, x, y, z, 89, 0, 0.5f, 0.2f, 0.2f, 1.0f, 1.0f, 0.8f, meta, 1);
			render_part(renderer, tile, x, y, z, 49, 0, 0.1f, 0.0f, 0.1f, 0.9f, 0.05f, 0.9f, meta, 0);
			break;
		}
		case R_HEDGE: {
			int t1 = levelGetTile(level, x + 1, y, z);
			int t2 = levelGetTile(level, x - 1, y, z);
			int t3 = levelGetTile(level, x, y, z + 1);
			int t4 = levelGetTile(level, x, y, z - 1);

			render_part(renderer, tile, x, y, z, tid, tdat, 0.1875f, 0.0f, 0.1875f, 0.8125f, 1.0f, 0.8125f, meta, 0);
			if (is_hedge_id(t1) || (t1 > 0 && t1 < 256 && arrSolid[t1]))
				render_part(renderer, tile, x, y, z, tid, tdat, 0.8125f, 0.0f, 0.1875f, 1.0f, 1.0f, 0.8125f, meta, 0);
			if (is_hedge_id(t2) || (t2 > 0 && t2 < 256 && arrSolid[t2]))
				render_part(renderer, tile, x, y, z, tid, tdat, 0.0f, 0.0f, 0.1875f, 0.1875f, 1.0f, 0.8125f, meta, 0);
			if (is_hedge_id(t3) || (t3 > 0 && t3 < 256 && arrSolid[t3]))
				render_part(renderer, tile, x, y, z, tid, tdat, 0.1875f, 0.0f, 0.8125f, 0.8125f, 1.0f, 1.0f, meta, 0);
			if (is_hedge_id(t4) || (t4 > 0 && t4 < 256 && arrSolid[t4]))
				render_part(renderer, tile, x, y, z, tid, tdat, 0.1875f, 0.0f, 0.0f, 0.8125f, 1.0f, 0.1875f, meta, 0);
			break;
		}
	}

	/* Restaura la caja de colision / seleccion del bloque */
	tileSetShape(tile, f->bounds.x1, f->bounds.y1, f->bounds.z1,
	                   f->bounds.x2, f->bounds.y2, f->bounds.z2);
}

/* ------------------------------------------------------------------ */
/* Rotacion al colocar (setPlacedBy)                                   */
/* ------------------------------------------------------------------ */
static void hook_setPlacedBy(void* self, void* level, int x, int y, int z, void* mob) {
	if (origSetPlacedBy) origSetPlacedBy(self, level, x, y, z, mob);
	if (mob && level && levelSetData) {
		/* En Entity de MCPE 0.8.1 ARMv7, yaw esta en offset 0x58 */
		float yaw = *(float*)((char*)mob + 0x58);
		levelSetData(level, x, y, z, calc_rot(yaw), 3);
	}
}

static void patch_tile_vtable(void* tile, void* pSetPlacedBy) {
	void** vptr = *(void***)tile;
	if (!vptr || !pSetPlacedBy) return;

	if (!customVtable) {
		int idx, found = -1;
		for (idx = 0; idx < 96; idx++) {
			if (vptr[idx] == pSetPlacedBy) {
				found = idx;
				break;
			}
		}
		if (found < 0) {
			LOG("Aviso: no se encontro setPlacedBy en vtable de Tile");
			return;
		}
		customVtable = calloc(96, sizeof(void*));
		memcpy(customVtable, vptr, 96 * sizeof(void*));
		((void**)customVtable)[found] = (void*)hook_setPlacedBy;
		LOG("Vtable personalizada creada (setPlacedBy en indice %d)", found);
	}
	*(void***)tile = (void**)customVtable;
}

/* ------------------------------------------------------------------ */
/* Creacion de Tiles, Items e Inventario Creativo                      */
/* ------------------------------------------------------------------ */
static void create_tiles(void) {
	int i;
	void* pSetPlacedBy = sym("_ZN4Tile11setPlacedByEP5LeveliiiP3Mob");
	if (tilesDone) return;
	tilesDone = 1;
	LOG("Creando %d bloques...", NFURN);

	for (i = 0; i < NFURN; i++) {
		Furn* f = &furn[i];
		void* mat; void* snd; char* texName; char* descName; void* tile;
		if (arrTiles[f->id] != NULL) {
			LOG("  id %d (%s) YA OCUPADO, se omite", f->id, f->desc);
			continue;
		}
		mat = (f->material == 1) ? matStone : ((f->material == 2) ? matCloth : ((f->material == 3 && matMetal) ? matMetal : matWood));
		snd = (f->material == 1) ? sndStone : ((f->material == 2) ? sndCloth : ((f->material == 3 && sndMetal) ? sndMetal : sndWood));

		tile = calloc(1, 1024);
		texName = make_str(f->baseTileId == 35 ? "wool" : (f->baseTileId == 4 ? "cobblestone" : (f->baseTileId == 42 ? "iron_block" : (f->baseTileId == 18 ? "leaves" : "planks"))));
		descName = make_str(f->desc);
		tileCtorStr(tile, f->id, &texName, mat);

		tileSetDestroyTime(tile, 1.0f);
		tileSetSound(tile, snd);
		tileSetDescId(tile, &descName);
		tileSetShape(tile, f->bounds.x1, f->bounds.y1, f->bounds.z1,
		                   f->bounds.x2, f->bounds.y2, f->bounds.z2);
		tileSetLightBlock(tile, 0);
		if (f->light > 0.0f) tileSetLightEmission(tile, f->light);

		arrSolid[f->id] = 0;
		arrTranslucent[f->id] = 1;
		f->tile = tile;
		patch_tile_vtable(tile, pSetPlacedBy);
		LOG("  OK id %d %s", f->id, f->desc);
	}
}

static void create_items(void) {
	int i;
	if (!tilesDone) return;
	for (i = 0; i < NFURN; i++) {
		Furn* f = &furn[i];
		void* item;
		if (!f->tile || arrItems[f->id] != NULL) continue;
		item = calloc(1, 512);
		tileItemCtor(item, f->id - 256);
	}
}

static void hook_invSetupDefault(void* self) {
	int i;
	origInvSetupDefault(self);
	if (!itemInstCtor || !fillingAddItem) return;

	for (i = 0; i < NFURN; i++) {
		Furn* f = &furn[i];
		char inst[64];
		if (!f->tile) continue;
		memset(inst, 0, sizeof(inst));
		itemInstCtor(inst, f->id, 1, 0);
		fillingAddItem(self, inst);
	}
	LOG("Muebles agregados al inventario creativo.");
}

/* ------------------------------------------------------------------ */
/* Hooks generales                                                     */
/* ------------------------------------------------------------------ */
static void hook_initTiles(void* a, void* b) {
	origInitTiles(a, b);
	create_tiles();
	create_items();
}

static void hook_initItems(void* a, void* b) {
	origInitItems(a, b);
	create_items();
}

static int hook_tess(void* self, void* tile, int x, int y, int z) {
	Furn* f = find_furn_by_tile(tile);
	if (f) {
		render_furniture(self, f, x, y, z);
		return 1;
	}
	return origTessInWorld(self, tile, x, y, z);
}

static void hook_i18n(char** ret, char** key) {
	int i;
	const char* k;
	origI18nGet(ret, key);
	k = key ? *key : NULL;
	if (!k) return;
	for (i = 0; i < NFURN; i++) {
		if (strstr(k, furn[i].desc)) {
			*ret = make_str(furn[i].name);
			return;
		}
	}
}

/* ------------------------------------------------------------------ */
/* Inicializacion                                                      */
/* ------------------------------------------------------------------ */
static void init(void) {
	void* hSub; F_Hook hook; int ok = 1;
	void* pInitTiles; void* pInitItems; void* pTess; void* pI18n;
	void* pInvSetup; void* pGetTex; void** pm;

	if (initDone) return;
	initDone = 1;
	LOG("=== Muebles PE 0.8.1 (addon nativo completo) iniciando ===");

	hMc = dlopen("libminecraftpe.so", RTLD_NOW | RTLD_GLOBAL);
	if (!hMc) { LOG("ABORTO: no pude abrir libminecraftpe.so"); return; }
	hSub = dlopen("libmcpelauncher_tinysubstrate.so", RTLD_NOW | RTLD_GLOBAL);
	if (!hSub) { LOG("ABORTO: no pude abrir tinysubstrate"); return; }
	hook = (F_Hook)dlsym(hSub, "MSHookFunction");
	if (!hook) { LOG("ABORTO: no existe MSHookFunction"); return; }

	tileCtorStr          = (F_TileCtorStr)sym("_ZN4TileC1EiSsPK8Material");
	tileItemCtor         = (F_TileItemCtor)sym("_ZN8TileItemC1Ei");
	tileSetDestroyTime   = (F_SetFloat)sym("_ZN4Tile14setDestroyTimeEf");
	tileSetLightEmission = (F_SetFloat)sym("_ZN4Tile16setLightEmissionEf");
	tileSetLightBlock    = (F_SetInt)sym("_ZN4Tile13setLightBlockEi");
	tileSetSound         = (F_SetPtr)sym("_ZN4Tile12setSoundTypeERKNS_9SoundTypeE");
	tileSetDescId        = (F_SetPtr)sym("_ZN4Tile16setDescriptionIdERKSs");
	tileSetShape         = (F_SetShape)sym("_ZN4Tile8setShapeEffffff");
	tessBlock            = (F_Tess)sym("_ZN12TileRenderer21tesselateBlockInWorldEP4Tileiii");
	levelGetTile         = (F_GetTile)sym("_ZN5Level7getTileEiii");
	levelGetData         = (F_GetData)sym("_ZN5Level7getDataEiii");
	levelSetData         = (F_SetData)sym("_ZN5Level7setDataEiiiii");
	itemInstCtor         = (F_ItemInstCtor)sym("_ZN12ItemInstanceC1Eiii");
	fillingAddItem       = (F_AddItem)sym("_ZN16FillingContainer7addItemEP12ItemInstance");

	arrTiles             = (void**)sym("_ZN4Tile5tilesE");
	arrItems             = (void**)sym("_ZN4Item5itemsE");
	arrSolid             = (unsigned char*)sym("_ZN4Tile5solidE");
	arrTranslucent       = (unsigned char*)sym("_ZN4Tile11translucentE");

	sndWood  = sym("_ZN4Tile10SOUND_WOODE");
	sndStone = sym("_ZN4Tile11SOUND_STONEE");
	sndCloth = sym("_ZN4Tile11SOUND_CLOTHE");
	sndMetal = sym("_ZN4Tile11SOUND_METALE");

	pm = (void**)sym("_ZN8Material4woodE");  matWood  = pm ? *pm : NULL;
	pm = (void**)sym("_ZN8Material5stoneE"); matStone = pm ? *pm : NULL;
	pm = (void**)sym("_ZN8Material5clothE"); matCloth = pm ? *pm : NULL;
	pm = (void**)sym("_ZN8Material5metalE"); matMetal = pm ? *pm : NULL;

	pInitTiles = sym("_ZN4Tile9initTilesESt10shared_ptrI12TextureAtlasE");
	pInitItems = sym("_ZN4Item9initItemsESt10shared_ptrI12TextureAtlasE");
	pTess      = sym("_ZN12TileRenderer16tesselateInWorldEP4Tileiii");
	pI18n      = sym("_ZN4I18n3getERKSs");
	pInvSetup  = sym("_ZN9Inventory12setupDefaultEv");
	pGetTex    = sym("_ZN4Tile10getTextureEii");
	tileGetTexture = (F_GetTex)pGetTex;

	if (!tileCtorStr || !tileItemCtor || !tileSetDestroyTime || !tileSetLightEmission ||
	    !tileSetLightBlock || !tileSetSound || !tileSetDescId || !tileSetShape || !tessBlock ||
	    !levelGetTile || !levelGetData || !levelSetData ||
	    !arrTiles || !arrItems || !arrSolid || !arrTranslucent ||
	    !sndWood || !sndStone || !sndCloth || !matWood || !matStone || !matCloth ||
	    !pInitTiles || !pInitItems || !pTess) ok = 0;

	if (!ok) { LOG("ABORTO: faltan simbolos criticos."); return; }

	hook(pInitTiles, (void*)hook_initTiles, (void**)&origInitTiles);
	hook(pInitItems, (void*)hook_initItems, (void**)&origInitItems);
	hook(pTess,      (void*)hook_tess,      (void**)&origTessInWorld);
	if (pI18n)     hook(pI18n,     (void*)hook_i18n,            (void**)&origI18nGet);
	if (pInvSetup) hook(pInvSetup, (void*)hook_invSetupDefault, (void**)&origInvSetupDefault);
	if (pGetTex)   hook(pGetTex,   (void*)hook_tileGetTexture,  (void**)&tileGetTexture);

	LOG("Hooks instalados correctamente.");
}

EXPORT int JNI_OnLoad(void* vm, void* reserved) {
	(void)vm; (void)reserved;
	init();
	return 0x00010002;
}
