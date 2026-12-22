/*
 * Muebles nativos para Minecraft PE 0.8.1 + BlockLauncher 1.6.11   (v0.4)
 *
 * Idea: NO se hereda de ninguna clase del juego. Todo se hace llamando por nombre
 * a funciones exportadas de libminecraftpe.so y enganchando unas pocas.
 *
 *   - Bloques:   se crean Tile normales con el constructor del propio juego.
 *   - Dibujo:    se engancha TileRenderer::tesselateInWorld y se dibujan varias cajas.
 *   - Giro:      se engancha TileItem::useOn; al colocar un mueble se guarda en su
 *                dato (0..3) hacia donde mira el jugador (Mob::getViewVector).
 *   - Uniones:   al dibujar se lee el mundo (Level::getTile / getData). El mundo se
 *                obtiene enganchando el constructor de TileRenderer y SOLO se usa si
 *                su vtable es la de Level / ServerLevel / MultiPlayerLevel.
 *   - Colores:   se copia la textura (24 bytes, justo despues del vptr del Tile) obtenida
 *                con Tile::getTextureUVCoordinateSet. Se autocomprueba al inicio.
 *   - Textos:    se arman a mano con el formato interno de std::string del juego.
 *
 * Cada funcion extra se APAGA sola si algo no cuadra. Log: adb logcat -s FurniturePE081
 */
#include <dlfcn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <android/log.h>

#define TAG "FurniturePE081"
#define LOG(...) __android_log_print(ANDROID_LOG_INFO, TAG, __VA_ARGS__)
#define EXPORT __attribute__((visibility("default")))
#define TEX_BYTES 24     /* sizeof(TextureUVCoordinateSet), visto en el constructor de Tile */
#define TEX_OFFSET 4     /* posicion dentro del Tile (justo despues del vptr)                */

typedef struct { float x1, y1, z1, x2, y2, z2; } Box;
enum { T_TABLE, T_CHAIR, T_COFFEE, T_CABINET, T_SOFA, T_LAMP, T_OVEN, T_HOOD, T_HEDGE };

typedef struct {
	int id; const char* desc; const char* name;
	const char* tex0; int idx0;   /* textura 0 (principal)                       */
	const char* tex1; int idx1;   /* textura 1 (NULL si no se usa)               */
	const char* tex2; int idx2;   /* textura 2 (NULL si no se usa)               */
	const char* tex3; int idx3;   /* textura 3 (NULL si no se usa)               */
	int material;          /* 0 madera, 1 piedra, 2 tela, 3 hojas */
	float light;           /* 0 = sin luz */
	int type;
	Box bounds;            /* caja de colision / seleccion (simetrica: no depende del giro) */
	void* tile;
	int multi;             /* 1 = usa varias texturas al dibujar */
	unsigned char blob[4][TEX_BYTES];
} Furn;

/* Texturas por pieza (las mismas que usa MrCrayfishFurnitureModPE.js):
 *  mesas / sillas / mesas de centro: 0 = tablero, asiento     1 = patas
 *  armario y mesita de noche:        0 = cuerpo (abedul)  1 = puerta (abeto)  2 = manijas (hierro)
 *  lampara:                          0 = pantalla (cuarzo) 1 = poste y base (lana blanca)
 *  horno:                            0 = cuerpo y respaldo (cuarzo)  1 = quemadores (obsidiana)  2 = puerta (piedra)
 *  campana:                          0 = base (losa)  1 = tapa (piedra)  2 = tunel (piedra luminosa)  3 = luz (obsidiana)
 *  setos / sofas:                    0 = todo
 */
static Furn furn[] = {
	{200, "furn_table_wood",   "Mesa de madera",           "planks",      0, "log",         0, NULL, 0, NULL, 0, 0, 0.0f, T_TABLE,   {0,0,0,1,1,1},                NULL, 0, {{0}}},
	{201, "furn_table_stone",  "Mesa de piedra",           "stone",       0, "cobblestone", 0, NULL, 0, NULL, 0, 1, 0.0f, T_TABLE,   {0,0,0,1,1,1},                NULL, 0, {{0}}},
	{202, "furn_chair_wood",   "Silla de madera",          "planks",      0, "log",         0, NULL, 0, NULL, 0, 0, 0.0f, T_CHAIR,   {0.1f,0,0.1f,0.9f,1.2f,0.9f}, NULL, 0, {{0}}},
	{203, "furn_chair_stone",  "Silla de piedra",          "stone",       0, "cobblestone", 0, NULL, 0, NULL, 0, 1, 0.0f, T_CHAIR,   {0.1f,0,0.1f,0.9f,1.2f,0.9f}, NULL, 0, {{0}}},
	{204, "furn_coffee_wood",  "Mesa de centro de madera", "planks",      0, "log",         0, NULL, 0, NULL, 0, 0, 0.0f, T_COFFEE,  {0,0,0,1,0.5f,1},             NULL, 0, {{0}}},
	{205, "furn_coffee_stone", "Mesa de centro de piedra", "stone",       0, "cobblestone", 0, NULL, 0, NULL, 0, 1, 0.0f, T_COFFEE,  {0,0,0,1,0.5f,1},             NULL, 0, {{0}}},
	{206, "furn_cabinet",      "Armario",                  "planks",      2, "planks",      1, "iron_block", 0, NULL, 0, 0, 0.0f, T_CABINET, {0,0,0,1,1,1},          NULL, 0, {{0}}},
	{207, "furn_sofa_white",   "Sofa blanco",              "wool",        0, NULL,          0, NULL, 0, NULL, 0, 2, 0.0f, T_SOFA,    {0,0,0,1,1.2f,1},             NULL, 0, {{0}}},
	{208, "furn_sofa_green",   "Sofa verde",               "wool",       13, NULL,          0, NULL, 0, NULL, 0, 2, 0.0f, T_SOFA,    {0,0,0,1,1.2f,1},             NULL, 0, {{0}}},
	{209, "furn_sofa_brown",   "Sofa marron",              "wool",       12, NULL,          0, NULL, 0, NULL, 0, 2, 0.0f, T_SOFA,    {0,0,0,1,1.2f,1},             NULL, 0, {{0}}},
	{210, "furn_sofa_red",     "Sofa rojo",                "wool",       14, NULL,          0, NULL, 0, NULL, 0, 2, 0.0f, T_SOFA,    {0,0,0,1,1.2f,1},             NULL, 0, {{0}}},
	{211, "furn_sofa_black",   "Sofa negro",               "wool",       15, NULL,          0, NULL, 0, NULL, 0, 2, 0.0f, T_SOFA,    {0,0,0,1,1.2f,1},             NULL, 0, {{0}}},
	{212, "furn_lamp",         "Lampara",                  "quartz_block", 1, "wool",       0, NULL, 0, NULL, 0, 0, 1.0f, T_LAMP,    {0.1f,0,0.1f,0.9f,0.9f,0.9f}, NULL, 0, {{0}}},
	{213, "furn_bedside",      "Mesita de noche",          "planks",      2, "planks",      1, "iron_block", 0, NULL, 0, 0, 0.0f, T_CABINET, {0,0,0,1,1,1},          NULL, 0, {{0}}},
	{214, "furn_oven",         "Horno",                    "quartz_block", 1, "obsidian",   0, "stone", 0, NULL, 0, 1, 0.0f, T_OVEN,    {0,0,0,1,1.1875f,1},          NULL, 0, {{0}}},
	{215, "furn_hood",         "Campana de horno",         "stone_slab",  0, "stone",       0, "glowstone", 0, "obsidian", 0, 1, 0.0f, T_HOOD, {0,0,0,1,1,1},        NULL, 0, {{0}}},
	{216, "furn_hedge_oak",    "Seto de roble",            "leaves",      4, NULL,          0, NULL, 0, NULL, 0, 3, 0.0f, T_HEDGE,   {0,0,0,1,1,1},                NULL, 0, {{0}}},
	{217, "furn_hedge_spruce", "Seto de abeto",            "leaves",      5, NULL,          0, NULL, 0, NULL, 0, 3, 0.0f, T_HEDGE,   {0,0,0,1,1,1},                NULL, 0, {{0}}},
	{218, "furn_hedge_birch",  "Seto de abedul",           "leaves",      6, NULL,          0, NULL, 0, NULL, 0, 3, 0.0f, T_HEDGE,   {0,0,0,1,1,1},                NULL, 0, {{0}}},
	{219, "furn_hedge_jungle", "Seto de jungla",           "leaves",      7, NULL,          0, NULL, 0, NULL, 0, 3, 0.0f, T_HEDGE,   {0,0,0,1,1,1},                NULL, 0, {{0}}}
};
#define NFURN ((int)(sizeof(furn) / sizeof(furn[0])))
#define ID_TABLE_A 200
#define ID_TABLE_B 201
#define ID_COFFEE_A 204
#define ID_COFFEE_B 205
#define ID_SOFA_A 207
#define ID_SOFA_B 211
#define ID_HEDGE_A 216
#define ID_HEDGE_B 219

static Furn* furn_by_id(int id) { int i; for (i = 0; i < NFURN; i++) if (furn[i].id == id) return &furn[i]; return NULL; }
static int is_rotatable(int id) {
	Furn* f = furn_by_id(id);
	return f && (f->type == T_CHAIR || f->type == T_CABINET || f->type == T_SOFA || f->type == T_OVEN || f->type == T_HOOD);
}

/* ---- std::string de libstdc++ (COW): un puntero a los caracteres; antes van
 *      {longitud, capacidad, referencias}. Referencias enormes = el juego nunca la libera. */
typedef struct { unsigned length; unsigned capacity; int refcount; char data[96]; } FakeRep;
static char* make_str(const char* s) {
	FakeRep* r = (FakeRep*)calloc(1, sizeof(FakeRep));
	size_t n = strlen(s); if (n > 90) n = 90;
	r->length = (unsigned)n; r->capacity = (unsigned)n; r->refcount = 0x3fffffff;
	memcpy(r->data, s, n);
	return r->data;
}

/* ---- funciones del juego ---- */
typedef void* (*F_TileCtorStr)(void*, int, char**, void*);
typedef void* (*F_TileItemCtor)(void*, int);
typedef void* (*F_SetFloat)(void*, float);
typedef void* (*F_SetInt)(void*, int);
typedef void* (*F_SetPtr)(void*, const void*);
typedef void* (*F_SetShape)(void*, float, float, float, float, float, float);
typedef int   (*F_Tess)(void*, void*, int, int, int);
typedef void  (*F_Init)(void*, void*);
typedef void  (*F_I18n)(char**, char**);
typedef void  (*F_Hook)(void*, void*, void**);
typedef int   (*F_LvlGet)(void*, int, int, int);
typedef void  (*F_LvlSetData)(void*, int, int, int, int);
typedef void  (*F_ViewVec)(void*, void*, float);
typedef void  (*F_GetTexUV)(void*, void*, char**, int);   /* (ret, this, nombre, indice) */
typedef void* (*F_TRCtor)(void*, void*);
typedef int   (*F_UseOn)(void*, void*, void*, void*, int, int, int, int, float, float, float);

static void* hMc = NULL;
static F_TileCtorStr   tileCtorStr;
static F_TileItemCtor  tileItemCtor;
static F_SetFloat      tileSetDestroyTime, tileSetLightEmission;
static F_SetInt        tileSetLightBlock;
static F_SetPtr        tileSetSound, tileSetDescId;
static F_SetShape      tileSetShape;
static F_Tess          tessBlock, origTessInWorld;
static F_Init          origInitTiles, origInitItems;
static F_I18n          origI18nGet;
static F_LvlGet        lvlGetTile, lvlGetData;
static F_LvlSetData    lvlSetDataAndUpdate;
static F_ViewVec       mobViewVector;
static F_GetTexUV      tileGetTexUV;
static F_TRCtor        origTRCtor;
static F_UseOn         origUseOn;
static void**          arrTiles;
static void**          arrItems;
static unsigned char*  arrSolid;
static unsigned char*  arrTranslucent;
static void* matWood; static void* matStone; static void* matCloth; static void* matLeaves;
static void* sndWood; static void* sndStone; static void* sndCloth; static void* sndGrass;
static void* vtLevel[3]; static int nvtLevel = 0;

static int tilesDone = 0, itemsDone = 0, initDone = 0;
static int featTexture = 0;     /* colores de textura verificados */
static int featLevelRead = 0;   /* se puede leer el mundo al dibujar */
static int featRotate = 0;      /* se puede girar al colocar */

static void* sym(const char* name) {
	void* p = dlsym(hMc, name);
	if (!p) LOG("FALTA simbolo: %s", name);
	return p;
}

/* ------------------------------------------------------------------ */
/* Textura                                                              */
/* ------------------------------------------------------------------ */
static int layoutKnown = 0;    /* 1 = la textura del juego se ve como 4 floats UV razonables */

/* Un indice de textura inexistente devuelve basura. Si sabemos como luce una textura
 * valida (4 floats entre 0 y 1), rechazamos lo que no se le parezca. */
static int uv_plausible(const unsigned char* b) {
	float f[6]; int i;
	memcpy(f, b, TEX_BYTES);
	for (i = 0; i < 6; i++) if (!(f[i] == f[i]) || f[i] > 100000.0f || f[i] < -100000.0f) return 0;
	for (i = 0; i < 4; i++) if (f[i] < -0.01f || f[i] > 1.01f) return 0;
	return 1;
}

static int set_texture(void* tile, const char* name, int idx) {
	char* nm = make_str(name);
	unsigned char buf[128];
	memset(buf, 0, sizeof(buf));
	tileGetTexUV(buf, tile, &nm, idx);
	if (layoutKnown && !uv_plausible(buf)) {
		LOG("  textura '%s' indice %d NO valida, se deja la por defecto", name, idx);
		return 0;
	}
	memcpy((unsigned char*)tile + TEX_OFFSET, buf, TEX_BYTES);
	return 1;
}

/* Autocomprobacion: lo que devuelve getTextureUVCoordinateSet(nombre,0) debe ser
 * IDENTICO a lo que el constructor dejo en el Tile. Si no, no tocamos texturas. */
static void selftest_texture(void* tile, const char* name) {
	char* nm = make_str(name);
	unsigned char buf[128];
	memset(buf, 0, sizeof(buf));
	tileGetTexUV(buf, tile, &nm, 0);
	if (memcmp(buf, (unsigned char*)tile + TEX_OFFSET, TEX_BYTES) == 0) {
		featTexture = 1;
		layoutKnown = uv_plausible((unsigned char*)tile + TEX_OFFSET);
		LOG("Autotest de textura OK (uv plausibles: %s): colores y texturas por pieza activos", layoutKnown ? "si" : "no verificable");
	} else {
		LOG("Autotest de textura FALLO: se usan solo texturas por defecto (indice 0)");
	}
}

/* Guarda las texturas de cada pieza. blob[0] = lo que el Tile tiene ahora.
 * Si una textura extra sale vacia (todo ceros) se usa la principal. */
static void prepare_blobs(Furn* f, void* tile) {
	const char* names[4]; int idxs[4]; int k;
	names[0] = f->tex0; idxs[0] = f->idx0;
	names[1] = f->tex1; idxs[1] = f->idx1;
	names[2] = f->tex2; idxs[2] = f->idx2;
	names[3] = f->tex3; idxs[3] = f->idx3;
	memcpy(f->blob[0], (unsigned char*)tile + TEX_OFFSET, TEX_BYTES);
	f->multi = 0;
	for (k = 1; k < 4; k++) {
		memcpy(f->blob[k], f->blob[0], TEX_BYTES);
		if (names[k] && featTexture) {
			unsigned char buf[128]; char* nm = make_str(names[k]); int nonzero = 0, j;
			memset(buf, 0, sizeof(buf));
			tileGetTexUV(buf, tile, &nm, idxs[k]);
			for (j = 0; j < TEX_BYTES; j++) if (buf[j]) nonzero = 1;
			if (nonzero && (!layoutKnown || uv_plausible(buf))) { memcpy(f->blob[k], buf, TEX_BYTES); f->multi = 1; }
			else LOG("  id %d: textura '%s' indice %d no valida, se usa la principal", f->id, names[k], idxs[k]);
		}
	}
}

/* ------------------------------------------------------------------ */
/* Crear bloques e items                                                */
/* ------------------------------------------------------------------ */
static void create_tiles(void) {
	int i, tested = 0;
	if (tilesDone) return;
	tilesDone = 1;
	LOG("Creando %d bloques...", NFURN);
	for (i = 0; i < NFURN; i++) {
		Furn* f = &furn[i];
		void* mat; void* snd; char* texName; char* descName; void* tile;
		if (arrTiles[f->id] != NULL) { LOG("  id %d (%s) YA OCUPADO, se omite", f->id, f->desc); continue; }
		mat = f->material == 1 ? matStone : (f->material == 2 ? matCloth : (f->material == 3 && matLeaves ? matLeaves : matWood));
		snd = f->material == 1 ? sndStone : (f->material == 2 ? sndCloth : (f->material == 3 && sndGrass ? sndGrass : sndWood));
		tile = calloc(1, 1024);
		texName = make_str(f->tex0);
		descName = make_str(f->desc);
		tileCtorStr(tile, f->id, &texName, mat);
		if (arrTiles[f->id] != tile)
			LOG("  id %d: tiles[id]=%p (esperado %p)", f->id, arrTiles[f->id], tile);
		if (tileGetTexUV && !tested) { selftest_texture(tile, f->tex0); tested = 1; }
		if (featTexture && f->idx0 != 0) set_texture(tile, f->tex0, f->idx0);
		prepare_blobs(f, tile);
		tileSetDestroyTime(tile, 1.0f);
		tileSetSound(tile, snd);
		tileSetDescId(tile, &descName);
		tileSetShape(tile, f->bounds.x1, f->bounds.y1, f->bounds.z1, f->bounds.x2, f->bounds.y2, f->bounds.z2);
		tileSetLightBlock(tile, 0);
		if (f->light > 0.0f) tileSetLightEmission(tile, f->light);
		arrSolid[f->id] = 0;
		arrTranslucent[f->id] = 1;
		f->tile = tile;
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
		if (arrItems[f->id] != item) LOG("  item id %d: Item::items[id]=%p (esperado %p)", f->id, arrItems[f->id], item);
		else itemsDone++;
	}
}

/* ------------------------------------------------------------------ */
/* Mundo al dibujar: se aprende del constructor de TileRenderer         */
/* ------------------------------------------------------------------ */
typedef struct { void* self; void* src; } RendEntry;
static RendEntry rend[16]; static int rendNext = 0; static void* lastLevel = NULL; static int warnedNoLevel = 0;

static int is_level_object(void* p) {
	int i; void* vptr;
	if (!p) return 0;
	vptr = *(void**)p;
	for (i = 0; i < nvtLevel; i++) if (vptr == vtLevel[i]) return 1;
	return 0;
}

static void* hook_trctor(void* self, void* src) {
	void* r = origTRCtor(self, src);
	if (is_level_object(src)) {
		int i;
		for (i = 0; i < 16; i++) if (rend[i].self == self) { rend[i].src = src; lastLevel = src; return r; }
		rend[rendNext].self = self; rend[rendNext].src = src; rendNext = (rendNext + 1) & 15;
		lastLevel = src;
	}
	return r;
}

static void* level_for(void* renderer) {
	int i;
	if (!featLevelRead) return NULL;
	for (i = 0; i < 16; i++) if (rend[i].self == renderer && rend[i].src) return rend[i].src;
	if (lastLevel) return lastLevel;
	if (!warnedNoLevel) { warnedNoLevel = 1; LOG("Aun no se conoce el mundo del renderer: sin giro ni uniones por ahora"); }
	return NULL;
}

/* ------------------------------------------------------------------ */
/* Dibujo de modelos                                                    */
/* ------------------------------------------------------------------ */
typedef struct { void* self; void* tile; void* level; int x, y, z; int k; int result; Furn* f; int slot; int cur; } Ctx;
#define USE(c, n) ((c)->slot = (n))

static void emit(Ctx* c, float x1, float y1, float z1, float x2, float y2, float z2) {
	int i;
	if (c->f->multi && c->slot != c->cur) {          /* cambia la textura del bloque para esta caja */
		memcpy((unsigned char*)c->tile + TEX_OFFSET, c->f->blob[c->slot], TEX_BYTES);
		c->cur = c->slot;
	}
	for (i = 0; i < c->k; i++) {   /* giro de 90 grados alrededor del centro: (x,z) -> (1-z, x) */
		float a = 1.0f - z2, b = 1.0f - z1, d = x1, e = x2;
		x1 = a; x2 = b; z1 = d; z2 = e;
	}
	tileSetShape(c->tile, x1, y1, z1, x2, y2, z2);
	c->result |= (tessBlock(c->self, c->tile, c->x, c->y, c->z) & 0xff);
}

static int tile_at(Ctx* c, int dx, int dz) {   /* id del bloque vecino; -1 si no se sabe */
	if (!c->level) return -1;
	return lvlGetTile(c->level, c->x + dx, c->y, c->z + dz) & 0xff;
}
static int is_table(int id)  { return id == ID_TABLE_A  || id == ID_TABLE_B; }
static int is_coffee(int id) { return id == ID_COFFEE_A || id == ID_COFFEE_B; }
static int is_sofa(int id)   { return id >= ID_SOFA_A && id <= ID_SOFA_B; }
static int is_hedge(int id)  { return id >= ID_HEDGE_A && id <= ID_HEDGE_B; }

static void draw_table(Ctx* c) {
	int fw = is_table(tile_at(c, 1, 0)), bk = is_table(tile_at(c, -1, 0));
	int lf = is_table(tile_at(c, 0, -1)), rt = is_table(tile_at(c, 0, 1));
	USE(c, 1);                                         /* patas */
	if (fw && rt && !lf && !bk)        emit(c, 0.175f, 0, 0.175f, 0.425f, 0.9f, 0.425f);
	else if (fw && !rt && lf && !bk)   emit(c, 0.175f, 0, 0.575f, 0.425f, 0.9f, 0.825f);
	else if (!fw && rt && !lf && bk)   emit(c, 0.575f, 0, 0.175f, 0.825f, 0.9f, 0.425f);
	else if (!fw && !rt && lf && bk)   emit(c, 0.575f, 0, 0.575f, 0.825f, 0.9f, 0.825f);
	else if (fw && !rt && !lf && !bk)  emit(c, 0.175f, 0, 0.375f, 0.425f, 0.9f, 0.625f);
	else if (!fw && rt && !lf && !bk)  emit(c, 0.375f, 0, 0.175f, 0.625f, 0.9f, 0.425f);
	else if (!fw && !rt && lf && !bk)  emit(c, 0.375f, 0, 0.575f, 0.625f, 0.9f, 0.825f);
	else if (!fw && !rt && !lf && bk)  emit(c, 0.575f, 0, 0.375f, 0.825f, 0.9f, 0.625f);
	else if (!fw && !rt && !lf && !bk) emit(c, 0.375f, 0, 0.375f, 0.625f, 0.9f, 0.625f);
	USE(c, 0);                                         /* tablero */
	emit(c, 0.0f, 0.9f, 0.0f, 1.0f, 1.0f, 1.0f);
}

static void draw_coffee(Ctx* c) {
	int fw = is_coffee(tile_at(c, 1, 0)), bk = is_coffee(tile_at(c, -1, 0));
	int lf = is_coffee(tile_at(c, 0, -1)), rt = is_coffee(tile_at(c, 0, 1));
	USE(c, 0);
	emit(c, 0.0f, 0.4f, 0.0f, 1.0f, 0.5f, 1.0f);      /* tablero */
	USE(c, 1);                                         /* patas */
	if (!bk && !lf) emit(c, 0.0f, 0, 0.0f, 0.1f, 0.4f, 0.1f);
	if (!bk && !rt) emit(c, 0.0f, 0, 0.9f, 0.1f, 0.4f, 1.0f);
	if (!fw && !lf) emit(c, 0.9f, 0, 0.0f, 1.0f, 0.4f, 0.1f);
	if (!fw && !rt) emit(c, 0.9f, 0, 0.9f, 1.0f, 0.4f, 1.0f);
}

static void draw_chair(Ctx* c) {
	USE(c, 1);                                         /* patas */
	emit(c, 0.1f, 0, 0.1f, 0.2f, 0.5f, 0.2f);
	emit(c, 0.8f, 0, 0.8f, 0.9f, 0.5f, 0.9f);
	emit(c, 0.8f, 0, 0.1f, 0.9f, 0.5f, 0.2f);
	emit(c, 0.1f, 0, 0.8f, 0.2f, 0.5f, 0.9f);
	USE(c, 0);                                         /* asiento y respaldo */
	emit(c, 0.1f, 0.5f, 0.1f, 0.9f, 0.6f, 0.9f);
	emit(c, 0.8f, 0.6f, 0.1f, 0.9f, 1.2f, 0.9f);
}

static void draw_cabinet(Ctx* c) {
	USE(c, 0); emit(c, 0, 0, 0, 1, 1, 1);                                          /* cuerpo */
	USE(c, 1); emit(c, -0.0625f, 0.0625f, 0.0625f, 0.5f, 0.9375f, 0.9375f);       /* puerta */
	USE(c, 2);                                                                     /* manijas */
	emit(c, -0.1f, 0.375f, 0.125f, 0.0f, 0.75f, 0.1875f);
	emit(c, -0.1f, 0.6875f, 0.1875f, 0.0f, 0.75f, 0.25f);
	emit(c, -0.1f, 0.375f, 0.1875f, 0.0f, 0.4375f, 0.25f);
}

static void draw_oven(Ctx* c) {
	USE(c, 0);                                                                     /* cuerpo y respaldo */
	emit(c, 0.0625f, 0.0f, 0.0625f, 0.9375f, 1.0f, 0.9375f);
	emit(c, 0.875f, 0.0f, 0.0624f, 1.0f, 1.1875f, 0.9376f);
	USE(c, 1);                                                                     /* quemadores */
	emit(c, 0.1875f, 0.5f, 0.1875f, 0.4325f, 1.0625f, 0.4375f);
	emit(c, 0.1875f, 0.5f, 0.5625f, 0.4325f, 1.0625f, 0.8125f);
	emit(c, 0.5625f, 0.5f, 0.1875f, 0.8125f, 1.0625f, 0.4375f);
	emit(c, 0.5625f, 0.5f, 0.5625f, 0.8125f, 1.0625f, 0.8125f);
	USE(c, 2);                                                                     /* puerta */
	emit(c, 0.0f, 0.2f, 0.2f, 0.0625f, 0.8125f, 0.8f);
}

static void draw_hood(Ctx* c) {
	int k0 = c->k;
	USE(c, 0); c->k = 0; emit(c, 0.0f, 0.025f, 0.0f, 1.0f, 0.2f, 1.0f);            /* base de la ventilacion (no gira) */
	USE(c, 1); emit(c, 0.0f, 0.2f, 0.0f, 1.0f, 0.25f, 1.0f);                       /* tapa (no gira) */
	USE(c, 2); c->k = k0; emit(c, 0.5f, 0.2f, 0.2f, 1.0f, 1.0f, 0.8f);             /* tunel (gira) */
	USE(c, 3); c->k = 0; emit(c, 0.1f, 0.0f, 0.1f, 0.9f, 0.05f, 0.9f);             /* luz */
	c->k = k0;
}

static void draw_hedge(Ctx* c) {
	USE(c, 0);
	emit(c, 0.1875f, 0.0f, 0.1875f, 0.8125f, 1.0f, 0.8125f);
	if (is_hedge(tile_at(c, 1, 0)))  emit(c, 0.8125f, 0.0f, 0.1875f, 1.0f, 1.0f, 0.8125f);
	if (is_hedge(tile_at(c, -1, 0))) emit(c, 0.0f, 0.0f, 0.1875f, 0.1875f, 1.0f, 0.8125f);
	if (is_hedge(tile_at(c, 0, 1)))  emit(c, 0.1875f, 0.0f, 0.8125f, 0.8125f, 1.0f, 1.0f);
	if (is_hedge(tile_at(c, 0, -1))) emit(c, 0.1875f, 0.0f, 0.0f, 0.8125f, 1.0f, 0.1875f);
}

static int sofa_neighbor(Ctx* c, int dx, int dz) {   /* gira el desplazamiento igual que las cajas */
	int i;
	for (i = 0; i < c->k; i++) { int t = dx; dx = -dz; dz = t; }
	return is_sofa(tile_at(c, dx, dz));
}
static void draw_sofa(Ctx* c) {
	USE(c, 0);
	emit(c, 0.0f, 0.0f, 0.0f, 1.0f, 0.6f, 1.0f);      /* asiento */
	emit(c, 0.75f, 0.6f, 0.0f, 1.0f, 1.2f, 1.0f);     /* respaldo */
	if (!sofa_neighbor(c, 0, -1)) emit(c, 0.0f, 0.5f, 0.0f, 0.75f, 0.9f, 0.12f);   /* brazo */
	if (!sofa_neighbor(c, 0, 1))  emit(c, 0.0f, 0.5f, 0.88f, 0.75f, 0.9f, 1.0f);   /* brazo */
}

static void draw_lamp(Ctx* c) {
	USE(c, 0);                                         /* pantalla */
	emit(c, 0.3f, 0.85f, 0.3f, 0.7f, 0.9f, 0.7f);
	emit(c, 0.2f, 0.8f, 0.2f, 0.8f, 0.85f, 0.8f);
	emit(c, 0.15f, 0.7f, 0.15f, 0.85f, 0.8f, 0.85f);
	emit(c, 0.1f, 0.5f, 0.1f, 0.9f, 0.7f, 0.9f);
	USE(c, 1);                                         /* poste y base */
	emit(c, 0.45f, 0.0f, 0.45f, 0.55f, 0.6f, 0.55f);
	emit(c, 0.25f, 0.0f, 0.25f, 0.75f, 0.3125f, 0.75f);
}

static int hook_tess(void* self, void* tile, int x, int y, int z) {
	int i;
	for (i = 0; i < NFURN; i++) {
		if (furn[i].tile == tile) {
			Furn* f = &furn[i];
			Ctx c;
			c.self = self; c.tile = tile; c.x = x; c.y = y; c.z = z; c.result = 0; c.f = f; c.slot = 0; c.cur = 0;
			c.level = level_for(self);
			c.k = 0;
			if (c.level && is_rotatable(f->id)) c.k = ((lvlGetData(c.level, x, y, z) & 3) + 1) & 3;
			switch (f->type) {
				case T_TABLE:   draw_table(&c); break;
				case T_CHAIR:   draw_chair(&c); break;
				case T_COFFEE:  draw_coffee(&c); break;
				case T_CABINET: draw_cabinet(&c); break;
				case T_SOFA:    draw_sofa(&c); break;
				case T_LAMP:    draw_lamp(&c); break;
				case T_OVEN:    draw_oven(&c); break;
				case T_HOOD:    draw_hood(&c); break;
				case T_HEDGE:   draw_hedge(&c); break;
			}
			if (c.cur != 0) memcpy((unsigned char*)tile + TEX_OFFSET, f->blob[0], TEX_BYTES);   /* textura de reposo */
			tileSetShape(tile, f->bounds.x1, f->bounds.y1, f->bounds.z1, f->bounds.x2, f->bounds.y2, f->bounds.z2);
			return c.result ? 1 : 0;
		}
	}
	return origTessInWorld(self, tile, x, y, z);
}

/* ------------------------------------------------------------------ */
/* Girar al colocar                                                     */
/* ------------------------------------------------------------------ */
static int facing_from_player(void* player) {
	float v[8]; float vx, vz, ax, az;
	memset(v, 0, sizeof(v));
	mobViewVector(v, player, 1.0f);
	vx = v[0]; vz = v[2];
	ax = vx < 0 ? -vx : vx; az = vz < 0 ? -vz : vz;
	if (!(ax + az > 0.05f) || ax > 2.0f || az > 2.0f) return 0;    /* valor raro: sin giro */
	if (az >= ax) return vz > 0 ? 0 : 2;
	return vx < 0 ? 1 : 3;
}

static int hook_useOn(void* self, void* item, void* player, void* level, int x, int y, int z, int face,
                      float fx, float fy, float fz) {
	int res = origUseOn(self, item, player, level, x, y, z, face, fx, fy, fz) & 0xff;
	if (res && featRotate && level && player && is_level_object(level)) {
		int px = x, py = y, pz = z, t;
		switch (face) {
			case 0: py--; break; case 1: py++; break; case 2: pz--; break;
			case 3: pz++; break; case 4: px--; break; case 5: px++; break;
		}
		t = lvlGetTile(level, px, py, pz) & 0xff;
		if (!is_rotatable(t)) { px = x; py = y; pz = z; t = lvlGetTile(level, px, py, pz) & 0xff; }
		if (is_rotatable(t)) {
			int r = facing_from_player(player);
			lvlSetDataAndUpdate(level, px, py, pz, r);
			LOG("Mueble %d colocado en (%d,%d,%d) mirando %d", t, px, py, pz, r);
		}
	}
	return res;
}

/* ------------------------------------------------------------------ */
/* Otros hooks                                                          */
/* ------------------------------------------------------------------ */
static void hook_initTiles(void* a, void* b) { LOG("Tile::initTiles llamado"); origInitTiles(a, b); create_tiles(); create_items(); }
static void hook_initItems(void* a, void* b) { LOG("Item::initItems llamado"); origInitItems(a, b); create_items(); }

static int logged_keys = 0;
static void hook_i18n(char** ret, char** key) {
	int i; const char* k;
	origI18nGet(ret, key);
	k = key ? *key : NULL;
	if (!k) return;
	for (i = 0; i < NFURN; i++) {
		if (strstr(k, furn[i].desc)) {
			if (logged_keys < 6) { LOG("I18n::get('%s') -> '%s'", k, furn[i].name); logged_keys++; }
			*ret = make_str(furn[i].name);
			return;
		}
	}
}

/* ------------------------------------------------------------------ */
/* Inicio                                                               */
/* ------------------------------------------------------------------ */
static void init(void) {
	void* hSub; F_Hook hook; void** pm;
	void *pInitTiles, *pInitItems, *pTess, *pI18n, *pTRCtor, *pUseOn;
	int core;
	if (initDone) return;
	initDone = 1;
	LOG("=== Muebles PE 0.8.1 v0.4 (addon nativo) iniciando ===");

	hMc = dlopen("libminecraftpe.so", RTLD_NOW | RTLD_GLOBAL);
	if (!hMc) { LOG("ABORTO: no pude abrir libminecraftpe.so (%s)", dlerror()); return; }
	hSub = dlopen("libmcpelauncher_tinysubstrate.so", RTLD_NOW | RTLD_GLOBAL);
	if (!hSub) { LOG("ABORTO: no pude abrir tinysubstrate (%s)", dlerror()); return; }
	hook = (F_Hook)dlsym(hSub, "MSHookFunction");
	if (!hook) { LOG("ABORTO: no existe MSHookFunction"); return; }

	/* --- nucleo (si falta algo de esto, no se engancha nada) --- */
	tileCtorStr          = (F_TileCtorStr)sym("_ZN4TileC1EiSsPK8Material");
	tileItemCtor         = (F_TileItemCtor)sym("_ZN8TileItemC1Ei");
	tileSetDestroyTime   = (F_SetFloat)sym("_ZN4Tile14setDestroyTimeEf");
	tileSetLightEmission = (F_SetFloat)sym("_ZN4Tile16setLightEmissionEf");
	tileSetLightBlock    = (F_SetInt)sym("_ZN4Tile13setLightBlockEi");
	tileSetSound         = (F_SetPtr)sym("_ZN4Tile12setSoundTypeERKNS_9SoundTypeE");
	tileSetDescId        = (F_SetPtr)sym("_ZN4Tile16setDescriptionIdERKSs");
	tileSetShape         = (F_SetShape)sym("_ZN4Tile8setShapeEffffff");
	tessBlock            = (F_Tess)sym("_ZN12TileRenderer21tesselateBlockInWorldEP4Tileiii");
	arrTiles             = (void**)sym("_ZN4Tile5tilesE");
	arrItems             = (void**)sym("_ZN4Item5itemsE");
	arrSolid             = (unsigned char*)sym("_ZN4Tile5solidE");
	arrTranslucent       = (unsigned char*)sym("_ZN4Tile11translucentE");
	sndWood  = sym("_ZN4Tile10SOUND_WOODE");
	sndStone = sym("_ZN4Tile11SOUND_STONEE");
	sndCloth = sym("_ZN4Tile11SOUND_CLOTHE");
	pm = (void**)sym("_ZN8Material4woodE");  matWood  = pm ? *pm : NULL;
	pm = (void**)sym("_ZN8Material5stoneE"); matStone = pm ? *pm : NULL;
	pm = (void**)sym("_ZN8Material5clothE"); matCloth = pm ? *pm : NULL;
	pm = (void**)dlsym(hMc, "_ZN8Material6leavesE"); matLeaves = pm ? *pm : NULL;   /* opcional */
	sndGrass = dlsym(hMc, "_ZN4Tile11SOUND_GRASSE");                                 /* opcional */
	pInitTiles = sym("_ZN4Tile9initTilesESt10shared_ptrI12TextureAtlasE");
	pInitItems = sym("_ZN4Item9initItemsESt10shared_ptrI12TextureAtlasE");
	pTess      = sym("_ZN12TileRenderer16tesselateInWorldEP4Tileiii");
	pI18n      = sym("_ZN4I18n3getERKSs");
	core = tileCtorStr && tileItemCtor && tileSetDestroyTime && tileSetLightEmission && tileSetLightBlock &&
	       tileSetSound && tileSetDescId && tileSetShape && tessBlock && arrTiles && arrItems && arrSolid &&
	       arrTranslucent && sndWood && sndStone && sndCloth && matWood && matStone && matCloth &&
	       pInitTiles && pInitItems && pTess;
	if (!core) { LOG("ABORTO: faltan simbolos del nucleo (ver lineas FALTA). No se engancha nada."); return; }

	/* --- extras: cada uno se apaga solo si falta algo --- */
	tileGetTexUV        = (F_GetTexUV)dlsym(hMc, "_ZN4Tile25getTextureUVCoordinateSetERKSsi");
	lvlGetTile          = (F_LvlGet)dlsym(hMc, "_ZN5Level7getTileEiii");
	lvlGetData          = (F_LvlGet)dlsym(hMc, "_ZN5Level7getDataEiii");
	lvlSetDataAndUpdate = (F_LvlSetData)dlsym(hMc, "_ZN5Level16setDataAndUpdateEiiii");
	mobViewVector       = (F_ViewVec)dlsym(hMc, "_ZNK3Mob13getViewVectorEf");
	pTRCtor             = dlsym(hMc, "_ZN12TileRendererC1EP11LevelSource");
	pUseOn              = dlsym(hMc, "_ZN8TileItem5useOnEP12ItemInstanceP6PlayerP5Leveliiiifff");
	{
		static const char* names[3] = {"_ZTV5Level", "_ZTV11ServerLevel", "_ZTV16MultiPlayerLevel"};
		int i;
		for (i = 0; i < 3; i++) {
			char* v = (char*)dlsym(hMc, names[i]);
			if (v) vtLevel[nvtLevel++] = v + 2 * sizeof(void*);    /* punto de entrada de la vtable */
		}
	}
	featLevelRead = (lvlGetTile && lvlGetData && pTRCtor && nvtLevel > 0);
	featRotate    = (lvlGetTile && lvlSetDataAndUpdate && mobViewVector && pUseOn && nvtLevel > 0);
	LOG("Extras: textura=%s lectura-mundo=%s giro=%s (vtables Level conocidas: %d)",
	    tileGetTexUV ? "posible" : "NO", featLevelRead ? "SI" : "NO", featRotate ? "SI" : "NO", nvtLevel);

	hook(pInitTiles, (void*)hook_initTiles, (void**)&origInitTiles);
	hook(pInitItems, (void*)hook_initItems, (void**)&origInitItems);
	hook(pTess,      (void*)hook_tess,      (void**)&origTessInWorld);
	if (pI18n) hook(pI18n, (void*)hook_i18n, (void**)&origI18nGet);
	if (featLevelRead) hook(pTRCtor, (void*)hook_trctor, (void**)&origTRCtor);
	if (featRotate)    hook(pUseOn,  (void*)hook_useOn,   (void**)&origUseOn);
	LOG("Hooks instalados");
}

EXPORT int JNI_OnLoad(void* vm, void* reserved) {
	(void)vm; (void)reserved;
	init();
	return 0x00010002;
}
