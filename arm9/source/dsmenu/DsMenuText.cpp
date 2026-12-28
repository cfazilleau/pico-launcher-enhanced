#include "common.h"
#include "DsMenuText.h"

static bool sFrench = false;

/// English, then French.
static const char* const sTexts[][2] =
{
    { "PICTOCHAT", "PICTOCHAT" },
    { "DS Download Play", "Téléchargement DS" },
    { "Settings", "Paramètres" },
    { "PictoChat / Download", "PictoChat / Téléch." },
    { "Top", "En haut" },
    { "Bottom", "En bas" },
    { "Hidden", "Masqués" },
    { "Folders", "Dossiers" },
    { "One list", "Une liste" },
    { "Shown", "Affichés" },
    { "Hidden files", "Fichiers cachés" },
    { "Shown", "Affichés" },
    { "Sort by", "Tri" },
    { "Name", "Nom" },
    { "Recent", "Récents" },
    { "Top buttons", "Barre du haut" },
    { "Scroll", "Défile" },
    { "Fixed", "Fixe" },
    { "Top screen", "Écran du haut" },
    { "Clock", "Horloge" },
    { "Cover", "Jaquette" },
    { "Sounds", "Sons" },
    { "Off", "Non" },
    { "On", "Oui" },
    { "Color", "Couleur" },
    { "Console", "Console" },
    { "Red", "Rouge" },
    { "Green", "Vert" },
    { "Pink", "Rose" },
    { "Language", "Langue" },
    { "Français", "Français" },
    { "English", "English" },
    { "Launcher", "Lanceur" },
    { "DS menu", "Menu DS" },
    { "Classic", "Classique" },
    { "B Back", "B Retour" },
    { "A Change", "A Changer" },
    { "A Select", "A Choisir" },
    { "Start OK", "Start OK" },
    { "Rename", "Renommer" },
    { "Move", "Déplacer" },
    { "Delete", "Supprimer" },
    { "New folder", "Nouveau dossier" },
    { "File", "Fichier" },
    { "Add to favorites", "Ajouter aux favoris" },
    { "Remove from favorites", "Retirer des favoris" },
    { "Mark as completed", "Marquer comme fini" },
    { "Not completed", "Pas encore fini" },
    { "Cheats", "Cheats" },
    { "X Turn all off", "X Tout désactiver" },
    { "Move to...", "Déplacer vers..." },
    { "Start Move here", "Start Déplacer ici" },
    { "SD card", "Carte SD" },
    { "Main save", "Sauvegarde principale" },
    { "Save", "Sauvegarde" },
    { "New save", "Nouvelle sauvegarde" },
    { "Start with an empty save", "Commencer à zéro" },
    { "Last used", "Dernière utilisée" },
    { "Never played", "Jamais jouée" },
    { "Parent folder", "Dossier parent" },
    { "game", "jeu" },
    { "games", "jeux" },
    { "Folder", "Dossier" },
    { "Delete this game?", "Supprimer ce jeu ?" },
    { "All its saves go with it.", "Ses sauvegardes aussi." },
    { "Its save stays on the card.", "Sa sauvegarde reste." },
    { "Delete this folder?", "Supprimer ce dossier ?" },
    { "It has to be empty.", "Il doit être vide." },
    { "Yes", "Oui" },
    { "No", "Non" },
    { "This is in the DS menu, which opens", "C'est dans le menu de la DS, qui" },
    { "when the console is turned on.", "s'ouvre quand on allume la console." },
    { "Turn it off now?", "L'éteindre maintenant ?" },
    { "Starting...", "Démarrage..." },
    { "space", "espace" },
    { "Shift", "Maj" },
    { "No cheats for this game", "Aucun cheat pour ce jeu" },
    { "Done", "C'est fait" },
    { "No game played yet", "Aucun jeu lancé" },
    { "Reading the card...", "Lecture de la carte..." },
    { "No games on the card", "Aucun jeu sur la carte" },
    { "One moment...", "Un instant..." },
    { "Started once", "Lancé une fois" },
    { "Started %d times", "Lancé %d fois" },
    { "Needs a DSi or 3DS", "Il faut une DSi ou 3DS" },
    { "Name too long for this save", "Nom trop long pour cette sauvegarde" },
    { "Folder path too long", "Chemin du dossier trop long" },
    { "Couldn't read the game", "Lecture du jeu impossible" },
    { "The game is no longer there", "Le jeu n'est plus là" },
    { "This name is already taken", "Ce nom est déjà pris" },
    { "This name can't be used", "Ce nom n'est pas permis" },
    { "This name is too long", "Ce nom est trop long" },
    { "The launcher needs this file", "Le lanceur a besoin de ce fichier" },
    { "Can't move it into itself", "Impossible dans lui-même" },
    { "Couldn't write to the card", "Écriture sur la carte impossible" },
    { "The folder isn't empty", "Le dossier n'est pas vide" },
    { "Not enough memory", "Mémoire insuffisante" },
    { "Some files are still left", "Il reste des fichiers" },
};
static_assert(sizeof(sTexts) / sizeof(sTexts[0]) == (u32)DsText::Count);

static const char* const sDayNames[2][7] =
{
    { "Su", "Mo", "Tu", "We", "Th", "Fr", "Sa" },
    { "Di", "Lu", "Ma", "Me", "Je", "Ve", "Sa" }
};

const char* GetDsText(DsText text)
{
    return sTexts[(u32)text][sFrench];
}

void SetDsMenuFrench(bool french)
{
    sFrench = french;
}

bool IsDsMenuFrench()
{
    return sFrench;
}

bool IsDsMenuOne(u32 count)
{
    return count == 1 || (count == 0 && sFrench);
}

const char* GetDsDayName(u32 day)
{
    return sDayNames[sFrench][day];
}
