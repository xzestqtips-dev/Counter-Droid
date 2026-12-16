"GameMenu"
{
	"1" { "label" "#GameUI_GameMenu_ResumeGame" "command" "ResumeGame" "OnlyInGame" "1" }
	"2" { "label" "#GameUI_GameMenu_Disconnect" "command" "Disconnect" "OnlyInGame" "1" }
	"3" { "label" "Choose Team" "command" "engine jointeam" "OnlyInGame" "1" }
	"4" { "label" "Choose Class" "command" "engine joinclass" "OnlyInGame" "1" }
	"5" { "label" "Drop Weapon" "command" "engine drop" "OnlyInGame" "1" }
	"6" { "label" "Restart Round" "command" "engine restart" "OnlyInGame" "1" }
	"7" { "label" "Change Map" "command" "engine changemap" "OnlyInGame" "1" }
	"11" { "label" "#GameUI_GameMenu_NewGame" "command" "OpenCreateMultiplayerGameDialog" }
	"12" { "label" "#GameUI_GameMenu_FindServers" "command" "OpenServerBrowser" }
	"13" { "label" "#GameUI_GameMenu_Options" "command" "OpenOptionsDialog" }
	"14" { "label" "#GameUI_GameMenu_Quit" "command" "Quit" }
}
