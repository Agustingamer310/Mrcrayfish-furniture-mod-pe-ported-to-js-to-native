// Script de ayuda para el addon nativo "Muebles PE 0.8.1" (v0.4).
// Importalo en BlockLauncher (Ajustes de ModPE) y activalo.
// IMPORTANTE: este script NO crea los bloques. Los crea el addon nativo (el APK).
// Aqui solo se dan los muebles y se agregan las recetas.
//   Escribe /muebles en el chat para recibir 16 de cada mueble.
var MUEBLES = [200, 201, 202, 203, 204, 205, 206, 207, 208, 209, 210, 211, 212,
               213, 214, 215, 216, 217, 218, 219];

// Ingredientes: planks=5, cobblestone=4, stick=280, wool=35, glowstone=89,
//               iron ingot=265, glass=20, leaves=18
// Formato: Item.addCraftRecipe(idResultado, cantidad, danio, [id, cantidad, danio, ...])
try {
	Item.addCraftRecipe(200, 1, 0, [5, 5, 0]);                 // mesa de madera
	Item.addCraftRecipe(201, 1, 0, [4, 5, 0]);                 // mesa de piedra
	Item.addCraftRecipe(202, 1, 0, [5, 3, 0]);                 // silla de madera
	Item.addCraftRecipe(203, 1, 0, [4, 3, 0]);                 // silla de piedra
	Item.addCraftRecipe(204, 1, 0, [5, 3, 0, 280, 2, 0]);      // mesa de centro madera
	Item.addCraftRecipe(205, 1, 0, [4, 3, 0, 280, 2, 0]);      // mesa de centro piedra
	Item.addCraftRecipe(206, 1, 0, [5, 6, 0]);                 // armario
	Item.addCraftRecipe(207, 1, 0, [35, 3, 0,  5, 3, 0]);      // sofa blanco
	Item.addCraftRecipe(208, 1, 0, [35, 3, 13, 5, 3, 0]);      // sofa verde
	Item.addCraftRecipe(209, 1, 0, [35, 3, 12, 5, 3, 0]);      // sofa marron
	Item.addCraftRecipe(210, 1, 0, [35, 3, 14, 5, 3, 0]);      // sofa rojo
	Item.addCraftRecipe(211, 1, 0, [35, 3, 15, 5, 3, 0]);      // sofa negro
	Item.addCraftRecipe(212, 1, 0, [89, 1, 0, 280, 1, 0, 35, 1, 0]); // lampara
	Item.addCraftRecipe(213, 1, 0, [5, 4, 0]);                 // mesita de noche
	Item.addCraftRecipe(214, 1, 0, [265, 5, 0, 4, 2, 0]);      // horno
	Item.addCraftRecipe(215, 1, 0, [265, 3, 0, 20, 1, 0]);     // campana de horno
	Item.addCraftRecipe(216, 1, 0, [18, 3, 0]);                // seto de roble
	Item.addCraftRecipe(217, 1, 0, [18, 3, 1]);                // seto de abeto
	Item.addCraftRecipe(218, 1, 0, [18, 3, 2]);                // seto de abedul
	Item.addCraftRecipe(219, 1, 0, [18, 3, 3]);                // seto de jungla
} catch (e) {}

function newLevel() {
	clientMessage("Muebles nativos v0.4 (script cargado): escribe /muebles");
	try {
		for (var i = 0; i < MUEBLES.length; i++) {
			Player.addItemCreativeInv(MUEBLES[i], 64, 0);
		}
	} catch (e) {}
}

function procCmd(cmd) {
	if (cmd == "muebles") {
		try {
			for (var i = 0; i < MUEBLES.length; i++) {
				Player.addItemInventory(MUEBLES[i], 16, 0);
			}
			clientMessage("Pedi 16 de cada mueble (ids 200 a 219). Si no los ves, el addon nativo no esta activo.");
		} catch (e) {
			clientMessage("No pude darte los muebles: " + e);
		}
	}
}
