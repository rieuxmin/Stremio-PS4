#include "i18n.h"

#include "../platform/platform.h"

#include <algorithm>
#include <cstring>
#include <string>
#include <unordered_map>

namespace i18n {

namespace {

const LanguageDef LANGUAGES[] = {
	{ "en", "English", "English" },
	{ "es", "Español", "Spanish" },
	{ "fr", "Français", "French" },
	{ "de", "Deutsch", "German" },
	{ "it", "Italiano", "Italian" },
	{ "pt_BR", "Português (Brasil)", "Portuguese (Brazil)" },
	{ "pt_PT", "Português (Portugal)", "Portuguese (Portugal)" },
	{ "ru", "Русский", "Russian" },
	{ "pl", "Polski", "Polish" },
	{ "tr", "Türkçe", "Turkish" },
	{ "nl", "Nederlands", "Dutch" },
	{ "sv", "Svenska", "Swedish" },
	{ "no", "Norsk", "Norwegian" },
	{ "da", "Dansk", "Danish" },
	{ "fi", "Suomi", "Finnish" },
	{ "cs", "Čeština", "Czech" },
	{ "hu", "Magyar", "Hungarian" },
	{ "ro", "Română", "Romanian" },
	{ "el", "Ελληνικά", "Greek" },
	{ "ja", "日本語", "Japanese" },
	{ "ko", "한국어", "Korean" },
	{ "zh_CN", "简体中文", "Simplified Chinese" },
	{ "zh_TW", "繁體中文", "Traditional Chinese" },
	{ "ar", "العربية", "Arabic" },
	{ "he", "עברית", "Hebrew" },
	{ "hi", "हिन्दी", "Hindi" },
	{ "id", "Bahasa Indonesia", "Indonesian" },
	{ "vi", "Tiếng Việt", "Vietnamese" }
};

const int LANG_COUNT = sizeof(LANGUAGES) / sizeof(LANGUAGES[0]);

// English (0):
const char *const STRINGS_EN[] = {
	"Home", "Discover", "Library", "Search", "Add-ons", "Settings",
	"Select", "Back", "Close", "Cancel", "Confirm", "Clear", "Search", "Delete", "Remove", "Enter", "Space", "Backspace", "Options",
	"Play", "Pause", "Play / Pause", "Seek", "Volume", "Mute", "Audio & subtitles", "Subtitles", "Audio", "Off", "In the video", "None in this video", "Loading…", "Buffering…", "Paused", "Failed to play stream", "UP NEXT", "Next Episode", "Play Now", "Dismiss", "Are you still watching?", "Continue Watching", "Stop Watching / Browse", "STILL WATCHING CHECK", "Low-brightness online wallpaper screensaver starts soon", "Press ○ to choose another stream",
	"In library", "+ Library", "Remove Library", "Play Trailer", "Season", "Episode", "Specials", "Director", "Cast", "See More", "Cast & Crew", "You Might Also Enjoy", "Select a Stream / Torrent", "Select Episode", "Aired", "SPOILER BLUR",
	"All", "Movies", "Series", "Other", "Last watched", "Name", "Times watched", "Select All", "Deselect All", "Delete Selected", "Clear Entire Library", "Your library is empty", "Add movies and series to your library to track them here", "Options Menu", "Remove from Library",
	"Search movies, series & actors…", "Actors & directors only", "All titles & crew", "Cleared search", "Results for", "No results found",
	"Language", "Account & Session", "Interface, Theme & Layout", "Playback & Subtitles", "Screensaver & \"Still Watching?\"", "Storage & Image Disk Cache", "UI scale", "Home row scale", "Display resolution & aspect ratio", "Color scheme & theme", "Custom theme & color wheel studio", "App text color", "Details page layout", "Blur unwatched episode images", "Video player decoder", "Autoplay next episode", "Next video popup duration", "Subtitle size", "Subtitle text color", "Subtitle style", "Subtitle delay", "Cosmic sleep screensaver", "Idle timeout", "Slide switch interval", "Sleep brightness", "Test Screensaver Now", "Episode pause check", "Check after episodes", "Screen dim timeout", "Max image disk cache", "Purge Image Cache", "Sign Out", "Enabled", "Disabled", "Default", "←  Back to Settings Categories",
	"Press any button on DualShock 4 to wake"
};

// Spanish (1):
const char *const STRINGS_ES[] = {
	"Inicio", "Descubrir", "Biblioteca", "Buscar", "Complementos", "Ajustes",
	"Seleccionar", "Atrás", "Cerrar", "Cancelar", "Confirmar", "Borrar", "Buscar", "Eliminar", "Quitar", "Entrar", "Espacio", "Retroceso", "Opciones",
	"Reproducir", "Pausar", "Reproducir / Pausar", "Buscar tiempo", "Volumen", "Silenciar", "Audio y subtítulos", "Subtítulos", "Audio", "Desactivado", "En el video", "Ninguno en este video", "Cargando…", "Almacenando…", "Pausado", "Error al reproducir", "A CONTINUACIÓN", "Siguiente episodio", "Ver ahora", "Descartar", "¿Sigues viendo?", "Seguir viendo", "Dejar de ver / Explorar", "CONTROL DE REPRODUCCIÓN", "El salvapantallas espacial se activará pronto", "Pulsa ○ para elegir otra transmisión",
	"En biblioteca", "+ Biblioteca", "Quitar de biblioteca", "Ver tráiler", "Temporada", "Episodio", "Especiales", "Director", "Reparto", "Ver más", "Reparto y equipo", "También te podría gustar", "Selecciona una fuente / torrent", "Elegir episodio", "Emitido", "CENSURA DE SPOILER",
	"Todo", "Películas", "Series", "Otro", "Visto recientemente", "Nombre", "Veces visto", "Seleccionar todo", "Deseleccionar todo", "Eliminar seleccionados", "Vaciar toda la biblioteca", "Tu biblioteca está vacía", "Añade películas y series para seguirlas aquí", "Menú de opciones", "Quitar de la biblioteca",
	"Buscar películas, series y actores…", "Solo actores y directores", "Todos los títulos", "Búsqueda borrada", "Resultados de", "No se encontraron resultados",
	"Idioma", "Cuenta y sesión", "Interfaz, tema y diseño", "Reproducción y subtítulos", "Salvapantallas y descanso", "Almacenamiento y caché", "Escala de interfaz", "Escala de filas", "Resolución y relación de aspecto", "Combinación de colores", "Taller de temas y rueda de color", "Color del texto", "Diseño de detalles", "Difuminar miniaturas no vistas", "Decodificador de video", "Reproducción automática", "Duración de aviso siguiente video", "Tamaño de subtítulos", "Color de subtítulos", "Estilo de subtítulos", "Retardo de subtítulos", "Salvapantallas cósmico", "Tiempo de inactividad", "Intervalo entre fotos", "Brillo de pantalla", "Probar salvapantallas ahora", "Aviso de descanso", "Preguntar tras episodios", "Tiempo para atenuar", "Límite de caché en disco", "Vaciar caché de imágenes", "Cerrar sesión", "Activado", "Desactivado", "Predeterminado", "←  Volver a categorías",
	"Pulsa cualquier botón del DualShock 4 para reactivar"
};

// French (2):
const char *const STRINGS_FR[] = {
	"Accueil", "Découvrir", "Bibliothèque", "Recherche", "Extensions", "Paramètres",
	"Sélectionner", "Retour", "Fermer", "Annuler", "Confirmer", "Effacer", "Rechercher", "Supprimer", "Retirer", "Entrée", "Espace", "Effacer car.", "Options",
	"Lecture", "Pause", "Lecture / Pause", "Naviguer", "Volume", "Muet", "Audio et sous-titres", "Sous-titres", "Audio", "Désactivé", "Intégré à la vidéo", "Aucun dans cette vidéo", "Chargement…", "Mise en mémoire…", "En pause", "Échec de lecture", "À SUIVRE", "Épisode suivant", "Regarder", "Ignorer", "Regardez-vous toujours ?", "Continuer", "Arrêter / Parcourir", "VÉRIFICATION DE VEILLE", "L'économiseur d'écran galaxie démarre bientôt", "Appuyez sur ○ pour choisir un autre flux",
	"Dans la bibliothèque", "+ Bibliothèque", "Retirer de la biblio", "Bande-annonce", "Saison", "Épisode", "Hors-série", "Réalisateur", "Distribution", "Voir plus", "Casting & Équipe", "Titres similaires", "Choisir une source / torrent", "Choisir un épisode", "Diffusé", "SPOILER MASQUÉ",
	"Tout", "Films", "Séries", "Autre", "Vus récemment", "Nom", "Plus visionnés", "Tout sélectionner", "Tout désélectionner", "Supprimer la sélection", "Vider toute la bibliothèque", "Votre bibliothèque est vide", "Ajoutez des films et séries pour les retrouver ici", "Menu Options", "Retirer de la bibliothèque",
	"Rechercher films, séries, acteurs…", "Acteurs et réalisateurs uniquement", "Tous les titres", "Recherche effacée", "Résultats pour", "Aucun résultat trouvé",
	"Langue", "Compte et session", "Interface, thème et affichage", "Lecture et sous-titres", "Économiseur d'écran et veille", "Stockage et cache disque", "Échelle de l'interface", "Échelle des rangées", "Résolution et format d'image", "Thème de couleurs", "Studio de thème et roue chromatique", "Couleur du texte", "Présentation des détails", "Flouter les aperçus non vus", "Décodeur vidéo", "Lecture automatique d'épisode", "Durée du compte à rebours", "Taille des sous-titres", "Couleur des sous-titres", "Style des sous-titres", "Décalage des sous-titres", "Écran de veille cosmique", "Délai d'inactivité", "Intervalle de diaporama", "Luminosité veille", "Tester l'économiseur d'écran", "Vérification de présence", "Pause après épisodes", "Délai d'atténuation", "Limite du cache disque", "Vider le cache d'images", "Déconnexion", "Activé", "Désactivé", "Par défaut", "←  Retour aux catégories",
	"Appuyez sur une touche de la DualShock 4 pour réveiller"
};

// German (3):
const char *const STRINGS_DE[] = {
	"Start", "Entdecken", "Bibliothek", "Suche", "Add-ons", "Einstellungen",
	"Auswählen", "Zurück", "Schließen", "Abbrechen", "Bestätigen", "Löschen", "Suchen", "Entfernen", "Löschen", "Eingabe", "Leerzeichen", "Rücktaste", "Optionen",
	"Abspielen", "Pause", "Wiedergabe / Pause", "Spulen", "Lautstärke", "Stumm", "Audio & Untertitel", "Untertitel", "Audio", "Aus", "Im Video", "Keine in diesem Video", "Laden…", "Puffern…", "Pausiert", "Fehler beim Abspielen", "ALS NÄCHSTES", "Nächste Folge", "Jetzt ansehen", "Verwerfen", "Schaust du noch?", "Weiterschauen", "Beenden & Stöbern", "INAKTIVITÄTS-CHECK", "Der Galaxie-Bildschirmschoner startet gleich", "Drücke ○ für einen anderen Stream",
	"In Bibliothek", "+ Bibliothek", "Aus Bibl. entfernen", "Trailer abspielen", "Staffel", "Folge", "Specials", "Regie", "Besetzung", "Mehr anzeigen", "Besetzung & Team", "Das könnte dir gefallen", "Stream / Torrent wählen", "Folge wählen", "Erstausstrahlung", "SPOILER-SCHUTZ",
	"Alle", "Filme", "Serien", "Sonstige", "Zuletzt gesehen", "Name", "Meistgesehen", "Alle auswählen", "Auswahl aufheben", "Ausgewählte löschen", "Ganze Bibliothek leeren", "Deine Bibliothek ist leer", "Füge Filme und Serien hinzu, um sie hier zu verwalten", "Optionsmenü", "Aus Bibliothek entfernen",
	"Filme, Serien & Schauspieler suchen…", "Nur Schauspieler & Regie", "Alle Titel & Personen", "Suche geleert", "Ergebnisse für", "Keine Treffer gefunden",
	"Sprache", "Konto & Sitzung", "Oberfläche, Design & Layout", "Wiedergabe & Untertitel", "Bildschirmschoner & Pause", "Speicher & Festplatten-Cache", "UI-Skalierung", "Zeilen-Skalierung", "Auflösung & Seitenverhältnis", "Farbschema", "Farbkreis & Design-Studio", "Textfarbe", "Detailansicht-Layout", "Ungesehene Episoden weichzeichnen", "Video-Decoder", "Automatische Wiedergabe", "Dauer der Folgen-Vorschau", "Untertitelgröße", "Untertitelfarbe", "Untertitelstil", "Untertitel-Verzögerung", "Kosmischer Bildschirmschoner", "Inaktivitätszeit", "Bildwechsel-Intervall", "Ruhe-Helligkeit", "Bildschirmschoner testen", "Pausen-Erinnerung", "Erinnerung nach Folgen", "Abdunkelungszeit", "Cache-Begrenzung", "Bildercache leeren", "Abmelden", "Aktiviert", "Deaktiviert", "Standard", "←  Zurück zu Kategorien",
	"Drücke eine beliebige Taste auf dem DualShock 4"
};

// Italian (4):
const char *const STRINGS_IT[] = {
	"Home", "Esplora", "Libreria", "Cerca", "Add-on", "Impostazioni",
	"Seleziona", "Indietro", "Chiudi", "Annulla", "Conferma", "Cancella", "Cerca", "Elimina", "Rimuovi", "Invio", "Spazio", "Backspace", "Opzioni",
	"Riproduci", "Pausa", "Riproduci / Pausa", "Scorri", "Volume", "Muto", "Audio e sottotitoli", "Sottotitoli", "Audio", "Disattivato", "Nel video", "Nessuno in questo video", "Caricamento…", "Buffering…", "In pausa", "Errore di riproduzione", "PROSSIMO EPISODIO", "Episodio successivo", "Guarda ora", "Ignora", "Stai ancora guardando?", "Continua a guardare", "Interrompi e sfoglia", "CONTROLLO ATTIVITÀ", "Il salvaschermo galattico si avvierà a breve", "Premi ○ per scegliere un altro flusso",
	"In libreria", "+ Libreria", "Rimuovi da libreria", "Guarda trailer", "Stagione", "Episodio", "Speciali", "Regista", "Cast", "Mostra altro", "Cast e troupe", "Potrebbe piacerti anche", "Scegli una sorgente / torrent", "Scegli episodio", "Trasmesso", "SFOCATURA SPOILER",
	"Tutti", "Film", "Serie TV", "Altro", "Visti di recente", "Nome", "Più visti", "Seleziona tutto", "Deseleziona tutto", "Elimina selezionati", "Svuota intera libreria", "La tua libreria è vuota", "Aggiungi film e serie TV per seguirli qui", "Menu Opzioni", "Rimuovi dalla libreria",
	"Cerca film, serie e attori…", "Solo attori e registi", "Tutti i titoli", "Ricerca cancellata", "Risultati per", "Nessun risultato trovato",
	"Lingua", "Account e sessione", "Interfaccia, tema e layout", "Riproduzione e sottotitoli", "Salvaschermo e pausa", "Archiviazione e cache disco", "Scala interfaccia", "Scala righe", "Risoluzione e proporzioni", "Combinazione colori", "Studio temi e ruota colori", "Colore testo", "Layout dettagli", "Sfoca miniature non viste", "Decodificatore video", "Riproduzione automatica", "Durata avviso prossimo video", "Dimensione sottotitoli", "Colore sottotitoli", "Stile sottotitoli", "Ritardo sottotitoli", "Salvaschermo cosmico", "Tempo di inattività", "Intervallo diapositive", "Luminosità riposo", "Prova salvaschermo ora", "Controllo visione continua", "Avviso dopo episodi", "Tempo oscuramento", "Limite cache su disco", "Svuota cache immagini", "Disconnetti", "Abilitato", "Disabilitato", "Predefinito", "←  Torna alle categorie",
	"Premi qualsiasi tasto sul DualShock 4 per riattivare"
};

// Portuguese - Brazil (5) & Portugal (6):
const char *const STRINGS_PT_BR[] = {
	"Início", "Descobrir", "Biblioteca", "Buscar", "Add-ons", "Configurações",
	"Selecionar", "Voltar", "Fechar", "Cancelar", "Confirmar", "Limpar", "Buscar", "Excluir", "Remover", "Entrar", "Espaço", "Apagar", "Opções",
	"Reproduzir", "Pausar", "Reproduzir / Pausar", "Avançar/Voltar", "Volume", "Mudo", "Áudio e legendas", "Legendas", "Áudio", "Desativado", "No vídeo", "Nenhum neste vídeo", "Carregando…", "Armazenando…", "Pausado", "Falha ao reproduzir", "A SEGUIR", "Próximo episódio", "Assistir agora", "Dispensar", "Ainda está assistindo?", "Continuar assistindo", "Parar e navegar", "VERIFICAÇÃO DE INATIVIDADE", "O descanso de tela cósmico começará em breve", "Pressione ○ para escolher outra transmissão",
	"Na biblioteca", "+ Biblioteca", "Remover da bibl.", "Ver trailer", "Temporada", "Episódio", "Especiais", "Direção", "Elenco", "Ver mais", "Elenco e equipe", "Você também pode gostar", "Selecione uma transmissão / torrent", "Escolher episódio", "Exibido", "CENSURA DE SPOILER",
	"Tudo", "Filmes", "Séries", "Outros", "Assistidos recentemente", "Nome", "Mais assistidos", "Selecionar tudo", "Desmarcar tudo", "Excluir selecionados", "Limpar biblioteca inteira", "Sua biblioteca está vazia", "Adicione filmes e séries para acompanhar aqui", "Menu de Opções", "Remover da biblioteca",
	"Buscar filmes, séries e atores…", "Apenas atores e diretores", "Todos os títulos", "Busca limpa", "Resultados para", "Nenhum resultado encontrado",
	"Idioma", "Conta e sessão", "Interface, tema e layout", "Reprodução e legendas", "Descanso de tela e pausa", "Armazenamento e cache", "Escala da interface", "Escala das linhas", "Resolução e proporção de tela", "Esquema de cores", "Estúdio de temas e roda de cores", "Cor do texto", "Layout da página de detalhes", "Desfocar episódios não vistos", "Decodificador de vídeo", "Reprodução automática", "Duração do aviso próximo vídeo", "Tamanho das legendas", "Cor das legendas", "Estilo das legendas", "Atraso das legendas", "Descanso de tela galáctico", "Tempo de inatividade", "Intervalo entre fotos", "Brilho do descanso", "Testar descanso de tela", "Verificação contínua", "Perguntar após episódios", "Tempo de escurecimento", "Limite de cache no disco", "Limpar cache de imagens", "Sair da conta", "Ativado", "Desativado", "Padrão", "←  Voltar às categorias",
	"Pressione qualquer botão no DualShock 4 para reativar"
};

const char *const STRINGS_PT_PT[] = {
	"Início", "Descobrir", "Biblioteca", "Pesquisar", "Suplementos", "Definições",
	"Selecionar", "Voltar", "Fechar", "Cancelar", "Confirmar", "Limpar", "Pesquisar", "Eliminar", "Remover", "Introduzir", "Espaço", "Apagar", "Opções",
	"Reproduzir", "Pausa", "Reproduzir / Pausa", "Procurar", "Volume", "Sem som", "Áudio e legendas", "Legendas", "Áudio", "Desativado", "No vídeo", "Nenhum neste vídeo", "A carregar…", "A processar…", "Em pausa", "Falha na reprodução", "A SEGUIR", "Próximo episódio", "Ver agora", "Ignorar", "Ainda está a ver?", "Continuar a ver", "Parar e explorar", "VERIFICAÇÃO DE ATIVIDADE", "A proteção de ecrã espacial inicia em breve", "Prima ○ para escolher outra fonte",
	"Na biblioteca", "+ Biblioteca", "Remover da bibl.", "Ver trailer", "Temporada", "Episódio", "Especiais", "Realizador", "Elenco", "Ver mais", "Elenco e equipa", "Também poderá gostar", "Selecione uma fonte / torrent", "Escolher episódio", "Transmitido", "OCULTAR SPOILERS",
	"Tudo", "Filmes", "Séries", "Outros", "Vistos recentemente", "Nome", "Mais vistos", "Selecionar tudo", "Desmarcar tudo", "Eliminar selecionados", "Limpar toda a biblioteca", "A sua biblioteca está vazia", "Adicione filmes e séries para os seguir aqui", "Menu de Opções", "Remover da biblioteca",
	"Pesquisar filmes, séries e atores…", "Apenas atores e realizadores", "Todos os títulos", "Pesquisa limpa", "Resultados para", "Sem resultados encontrados",
	"Idioma", "Conta e sessão", "Interface, tema e esquema", "Reprodução e legendas", "Proteção de ecrã e pausa", "Armazenamento e cache", "Escala da interface", "Escala das linhas", "Resolução e proporção", "Esquema de cores", "Estúdio de temas e roda de cores", "Cor do texto", "Esquema de detalhes", "Desfocar episódios não vistos", "Descodificador de vídeo", "Reprodução automática", "Duração do aviso seguinte", "Tamanho das legendas", "Cor das legendas", "Estilo das legendas", "Atraso das legendas", "Proteção de ecrã cósmica", "Tempo de inatividade", "Intervalo de diapositivos", "Brilho em repouso", "Testar proteção de ecrã", "Pausa automática de episódios", "Verificar após episódios", "Tempo de escurecimento", "Limite de cache em disco", "Limpar cache de imagens", "Terminar sessão", "Ativado", "Desativado", "Predefinido", "←  Voltar às categorias",
	"Prima qualquer botão no DualShock 4 para acordar"
};

// Russian (7):
const char *const STRINGS_RU[] = {
	"Главная", "Каталог", "Библиотека", "Поиск", "Плагины", "Настройки",
	"Выбрать", "Назад", "Закрыть", "Отмена", "Подтвердить", "Очистить", "Искать", "Удалить", "Убрать", "Ввод", "Пробел", "Стереть", "Опции",
	"Воспроизведение", "Пауза", "Воспроизведение / Пауза", "Перемотка", "Громкость", "Без звука", "Аудио и субтитры", "Субтитры", "Аудио", "Отключено", "В видео", "Нет в этом видео", "Загрузка…", "Буферизация…", "На паузе", "Ошибка воспроизведения", "СЛЕДУЮЩАЯ СЕРИЯ", "Следующая серия", "Смотреть сейчас", "Скрыть", "Вы ещё смотрите?", "Продолжить просмотр", "Завершить и выйти", "ПРОВЕРКА АКТИВНОСТИ", "Космическая заставка запустится в ближайшее время", "Нажмите ○ для выбора другого источника",
	"В библиотеке", "+ Библиотека", "Удалить из библ.", "Смотреть трейлер", "Сезон", "Серия", "Спецвыпуски", "Режиссёр", "В ролях", "Подробнее", "Актёры и авторы", "Вам может понравиться", "Выберите источник / торрент", "Выбор серии", "Премьера", "СКРЫТИЕ СПОЙЛЕРА",
	"Все", "Фильмы", "Сериалы", "Другое", "Недавно просмотренные", "По названию", "Часто просматриваемые", "Выбрать всё", "Снять выбор", "Удалить выбранное", "Очистить всю библиотеку", "Ваша библиотека пуста", "Добавляйте фильмы и сериалы, чтобы следить за ними", "Меню опций", "Удалить из библиотеки",
	"Поиск фильмов, сериалов и актёров…", "Только актёры и режиссёры", "Все материалы", "Поиск очищен", "Результаты для", "Ничего не найдено",
	"Язык", "Аккаунт и сессия", "Интерфейс, тема и оформление", "Воспроизведение и субтитры", "Заставка и пауза", "Память и дисковый кэш", "Масштаб интерфейса", "Масштаб рядов карточек", "Разрешение и пропорции экрана", "Цветовая схема", "Студия тем и цветовой круг", "Цвет текста", "Макет страницы описания", "Размывать превью новых серий", "Видеодекодер", "Автовоспроизведение серий", "Таймер всплывающего окна", "Размер субтитров", "Цвет субтитров", "Стиль субтитров", "Задержка субтитров", "Космическая заставка", "Время до заставки", "Интервал смены фото", "Яркость сна", "Тест заставки сейчас", "Проверка долгого просмотра", "Проверять через серий", "Время до затухания", "Предел кэша на диске", "Очистить кэш изображений", "Выйти из аккаунта", "Включено", "Отключено", "По умолчанию", "←  Назад к категориям",
	"Нажмите любую кнопку на DualShock 4 для выхода из сна"
};

// Polish (8):
const char *const STRINGS_PL[] = {
	"Główna", "Odkrywaj", "Biblioteka", "Szukaj", "Wtyczki", "Ustawienia",
	"Wybierz", "Wstecz", "Zamknij", "Anuluj", "Zatwierdź", "Wyczyść", "Szukaj", "Usuń", "Usuń", "Enter", "Spacja", "Backspace", "Opcje",
	"Odtwarzaj", "Pauza", "Odtwarzaj / Pauza", "Przewijanie", "Głośność", "Wycisz", "Dźwięk i napisy", "Napisy", "Dźwięk", "Wyłączone", "W pliku wideo", "Brak w tym wideo", "Wczytywanie…", "Buforowanie…", "Wstrzymano", "Błąd odtwarzania", "NASTĘPNIE", "Następny odcinek", "Oglądaj teraz", "Odrzuć", "Czy nadal oglądasz?", "Kontynuuj oglądanie", "Zatrzymaj i przeglądaj", "KONTROLA AKTYWNOŚCI", "Wygaszacz kosmiczny włączy się za chwilę", "Naciśnij ○, aby wybrać inne źródło",
	"W bibliotece", "+ Biblioteka", "Usuń z biblioteki", "Zwiastun", "Sezon", "Odcinek", "Specjalne", "Reżyseria", "Obsada", "Więcej", "Obsada i twórcy", "Może Ci się spodobać", "Wybierz źródło / torrent", "Wybierz odcinek", "Premiera", "UKRYCIE SPOILERA",
	"Wszystko", "Filmy", "Seriale", "Inne", "Ostatnio oglądane", "Nazwa", "Najczęściej oglądane", "Zaznacz wszystko", "Odznacz wszystko", "Usuń zaznaczone", "Wyczyść całą bibliotekę", "Twoja biblioteka jest pusta", "Dodaj filmy i seriale, aby je tutaj śledzić", "Menu opcji", "Usuń z biblioteki",
	"Szukaj filmów, seriali, obsady…", "Tylko aktorzy i reżyserzy", "Wszystkie tytuły", "Wyczyszczono wyszukiwanie", "Wyniki dla", "Brak wyników",
	"Język", "Konto i sesja", "Interfejs, motyw i układ", "Odtwarzanie i napisy", "Wygaszacz ekranu i pauza", "Pamięć i pamięć podręczna", "Skala interfejsu", "Skala kafelków", "Rozdzielczość i format obrazu", "Motyw kolorystyczny", "Koło kolorów i własny motyw", "Kolor tekstu", "Układ strony szczegółów", "Rozmyj nieobejrzane odcinki", "Dekoder wideo", "Automatyczne odtwarzanie", "Czas wyświetlania powiadomienia", "Rozmiar napisów", "Kolor napisów", "Styl napisów", "Opóźnienie napisów", "Kosmiczny wygaszacz ekranu", "Czas bezczynności", "Czas zmiany slajdu", "Jasność wygaszacza", "Przetestuj wygaszacz teraz", "Sprawdzanie obecności", "Pytaj po odcinkach", "Czas do wygaszenia", "Limit pamięci podręcznej", "Wyczyść pamięć podręczną", "Wyloguj się", "Włączone", "Wyłączone", "Domyślne", "←  Powrót do kategorii",
	"Naciśnij dowolny przycisk na DualShock 4, aby wybudzić"
};

// Turkish (9):
const char *const STRINGS_TR[] = {
	"Ana Sayfa", "Keşfet", "Kütüphane", "Ara", "Eklentiler", "Ayarlar",
	"Seç", "Geri", "Kapat", "İptal", "Onayla", "Temizle", "Ara", "Sil", "Kaldır", "Giriş", "Boşluk", "Geri Tuşu", "Seçenekler",
	"Oynat", "Duraklat", "Oynat / Duraklat", "Sarma", "Ses Düzeyi", "Sesi Kapat", "Ses ve Altyazı", "Altyazı", "Ses", "Kapalı", "Videoya gömülü", "Bu videoda yok", "Yükleniyor…", "Arabelleğe alınıyor…", "Duraklatıldı", "Oynatma hatası", "SIRADAKİ", "Sonraki Bölüm", "Şimdi İzle", "Kapat", "Hâlâ izliyor musunuz?", "İzlemeye Devam Et", "Durdur ve Göz At", "HIZLI UYKU KONTROLÜ", "Düşük parlaklıklı uzay ekran koruyucu birazdan başlıyor", "Farklı bir kaynak seçmek için ○ tuşuna basın",
	"Kütüphanede", "+ Kütüphane", "Kütüphaneden Çıkar", "Fragmanı Oynat", "Sezon", "Bölüm", "Özel Bölümler", "Yönetmen", "Oyuncular", "Daha Fazla", "Oyuncular ve Ekip", "Bunları da Beğenebilirsiniz", "Bir Akış / Torrent Seçin", "Bölüm Seç", "Yayın Tarihi", "SPOILER KORUMASI",
	"Tümü", "Filmler", "Diziler", "Diğer", "Son İzlenenler", "İsim", "Çok İzlenenler", "Tümünü Seç", "Seçimi Kaldır", "Seçilenleri Sil", "Tüm Kütüphaneyi Temizle", "Kütüphaneniz boş", "Takip etmek için film ve dizileri kütüphanenize ekleyin", "Seçenekler Menüsü", "Kütüphaneden Kaldır",
	"Film, dizi ve oyuncu ara…", "Yalnızca oyuncu ve yönetmenler", "Tüm başlıklar", "Arama temizlendi", "Arama sonuçları:", "Sonuç bulunamadı",
	"Dil", "Hesap ve Oturum", "Arayüz, Tema ve Düzen", "Oynatma ve Altyazılar", "Ekran Koruyucu ve Uyku", "Depolama ve Disk Önbelleği", "Arayüz Ölçeği", "Satır Ölçeği", "Çözünürlük ve En-Boy Oranı", "Renk Teması", "Özel Tema ve Renk Çarkı", "Metin Rengi", "Ayrıntı Sayfası Düzeni", "İzlenmemiş Bölüm Görsellerini Bulanıklaştır", "Video Çözücü", "Sonraki Bölümü Otomatik Oynat", "Sonraki Video Bildirim Süresi", "Altyazı Boyutu", "Altyazı Rengi", "Altyazı Biçimi", "Altyazı Gecikmesi", "Kozmik Ekran Koruyucu", "Boşta Kalma Süresi", "Fotoğraf Değişme Aralığı", "Uyku Parlaklığı", "Ekran Koruyucuyu Şimdi Dene", "İzleme Hatırlatıcısı", "Kaç Bölümde Bir Sorulsun", "Kararma Süresi", "Disk Önbellek Sınırı", "Görsel Önbelleğini Temizle", "Çıkış Yap", "Etkin", "Devre Dışı", "Varsayılan", "←  Ayar Kategorilerine Dön",
	"Uyandırmak için DualShock 4 üzerinde herhangi bir tuşa basın"
};

// Dutch (10):
const char *const STRINGS_NL[] = {
	"Start", "Ontdekken", "Bibliotheek", "Zoeken", "Add-ons", "Instellingen",
	"Selecteren", "Terug", "Sluiten", "Annuleren", "Bevestigen", "Wissen", "Zoeken", "Verwijderen", "Wissen", "Enter", "Spatie", "Backspace", "Opties",
	"Afspelen", "Pauze", "Afspelen / Pauze", "Spoelen", "Volume", "Dempen", "Audio & ondertitels", "Ondertitels", "Audio", "Uit", "In de video", "Geen in deze video", "Laden…", "Bufferen…", "Gepauzeerd", "Afspelen mislukt", "HIERNA", "Volgende aflevering", "Nu afspelen", "Sluiten", "Kijk je nog steeds?", "Verder kijken", "Stoppen & bladeren", "KIJKCONTROLE", "Schermbeveiliging start binnenkort", "Druk op ○ om een andere stream te kiezen",
	"In bibliotheek", "+ Bibliotheek", "Uit bibl. halen", "Trailer afspelen", "Seizoen", "Aflevering", "Specials", "Regisseur", "Cast", "Meer zien", "Cast & Crew", "Misschien vind je dit ook leuk", "Kies een stream / torrent", "Kies aflevering", "Uitgezonden", "SPOILER-WAARSCHUWING",
	"Alles", "Films", "Series", "Overig", "Laatst bekeken", "Naam", "Meest bekeken", "Alles selecteren", "Niets selecteren", "Selectie verwijderen", "Hele bibliotheek wissen", "Je bibliotheek is leeg", "Voeg films en series toe om ze hier te volgen", "Optiemenu", "Verwijderen uit bibliotheek",
	"Zoek films, series en acteurs…", "Alleen acteurs & regisseurs", "Alle titels & crew", "Zoekopdracht gewist", "Resultaten voor", "Geen resultaten gevonden",
	"Taal", "Account & sessie", "Interface, thema & indeling", "Afspelen & ondertitels", "Schermbeveiliging & slaapstand", "Opslag & schijfcache", "UI-schaal", "Rij-schaal", "Schermresolutie & beeldverhouding", "Kleurenschema", "Themastudio & kleurenwiel", "Tekstkleur", "Indeling detailpagina", "Onbekeken afleveringen vervagen", "Videodecoder", "Volgende aflevering automatisch", "Duur melding volgende video", "Ondertitelgrootte", "Ondertitelkleur", "Ondertitelstijl", "Ondertitelvertraging", "Kosmische schermbeveiliging", "Inactiviteitstijd", "Diaduur", "Slaaphelderheid", "Schermbeveiliging testen", "Pauzecontrole afleveringen", "Controleren na afleveringen", "Dimtijd scherm", "Max. schijfcache", "Afbeeldingscache wissen", "Uitloggen", "Ingeschakeld", "Uitgeschakeld", "Standaard", "←  Terug naar categorieën",
	"Druk op een knop op de DualShock 4 om te ontwaken"
};

// Swedish (11):
const char *const STRINGS_SV[] = {
	"Hem", "Upptäck", "Bibliotek", "Sök", "Tillägg", "Inställningar",
	"Välj", "Tillbaka", "Stäng", "Avbryt", "Bekräfta", "Rensa", "Sök", "Ta bort", "Radera", "Enter", "Mellanslag", "Backsteg", "Alternativ",
	"Spela", "Pausa", "Spela / Pausa", "Spola", "Volym", "Ljudlös", "Ljud & undertexter", "Undertexter", "Ljud", "Av", "I videon", "Inga i denna video", "Laddar…", "Buffrar…", "Pausad", "Kunde inte spela upp", "NÄSTA", "Nästa avsnitt", "Spela nu", "Avfärda", "Tittar du fortfarande?", "Fortsätt titta", "Sluta titta / Bläddra", "AKTIVITETSKONTROLL", "Rymdskärmsläckaren startar snart", "Tryck ○ för att välja en annan ström",
	"I biblioteket", "+ Bibliotek", "Ta bort från bibl.", "Spela trailer", "Säsong", "Avsnitt", "Specialavsnitt", "Regissör", "Medverkande", "Visa mer", "Medverkande & team", "Du kanske också gillar", "Välj en ström / torrent", "Välj avsnitt", "Sändes", "SPOILERSKYDD",
	"Alla", "Filmer", "Serier", "Övrigt", "Senast sedda", "Namn", "Mest sedda", "Markera alla", "Avmarkera alla", "Ta bort markerade", "Rensa hela biblioteket", "Ditt bibliotek är tomt", "Lägg till filmer och serier för att följa dem här", "Alternativmeny", "Ta bort från biblioteket",
	"Sök filmer, serier och skådespelare…", "Endast skådespelare & regissörer", "Alla titlar", "Sökning rensad", "Resultat för", "Inga resultat hittades",
	"Språk", "Konto & session", "Gränssnitt, tema & layout", "Uppspelning & undertexter", "Skärmsläckare & viloläge", "Lagring & bildcache", "UI-skala", "Radskala", "Upplösning & bildförhållande", "Färgschema", "Temastudio & färghjul", "Textfärg", "Detaljsidans layout", "Gör osedda avsnitt suddiga", "Videodekoder", "Spela nästa avsnitt automatiskt", "Tid för nästa video-ruta", "Textstorlek", "Textfärg undertext", "Undertextstil", "Undertextfördröjning", "Kosmisk skärmsläckare", "Inaktivitetstid", "Bildväxlingsintervall", "Vilolägesljusstyrka", "Testa skärmsläckare nu", "Pauskontroll", "Kontrollera efter avsnitt", "Tona ner efter", "Max bildcache på disk", "Rensa bildcache", "Logga ut", "Aktiverad", "Inaktiverad", "Standard", "←  Tillbaka till kategorier",
	"Tryck på valfri knapp på DualShock 4 för att väcka"
};

// Norwegian (12):
const char *const STRINGS_NO[] = {
	"Hjem", "Utforsk", "Bibliotek", "Søk", "Tillegg", "Innstillinger",
	"Velg", "Tilbake", "Lukk", "Avbryt", "Bekreft", "Tøm", "Søk", "Slett", "Fjern", "Enter", "Mellomrom", "Rettetast", "Valg",
	"Spill av", "Pause", "Spill / Pause", "Spol", "Volum", "Demp", "Lyd og undertekster", "Undertekster", "Lyd", "Av", "I videoen", "Ingen i denne videoen", "Laster…", "Bufrer…", "Pauset", "Kunne ikke spille av", "NESTE", "Neste episode", "Spill nå", "Avvis", "Ser du fortsatt?", "Fortsett å se", "Stopp og bla", "AKTIVITETSSJEKK", "Romskjermsparer starter snart", "Trykk ○ for å velge en annen strøm",
	"I biblioteket", "+ Bibliotek", "Fjern fra bibl.", "Spill trailer", "Sesong", "Episode", "Spesialer", "Regissør", "Skuespillere", "Se mer", "Skuespillere og crew", "Du liker kanskje også", "Velg en strøm / torrent", "Velg episode", "Sendt", "SPOILERSLØRING",
	"Alle", "Filmer", "Serier", "Annet", "Sist sett", "Navn", "Mest sett", "Velg alle", "Opphev valg", "Slett valgte", "Tøm hele biblioteket", "Biblioteket ditt er tomt", "Legg til filmer og serier for å følge dem her", "Valgmeny", "Fjern fra biblioteket",
	"Søk etter filmer, serier og skuespillere…", "Kun skuespillere og regissører", "Alle titler", "Søk tømt", "Resultater for", "Ingen treff funnet",
	"Språk", "Konto og økt", "Grensesnitt, tema og oppsett", "Avspilling og undertekster", "Skjermsparer og hvilemodus", "Lagring og hurtigbuffer", "UI-skalering", "Radskalering", "Oppløsning og sideforhold", "Fargetema", "Temastudio og fargehjul", "Tekstfarge", "Detaljsideoppsett", "Gjør usette episoder uskarpe", "Videodekoder", "Spill neste episode automatisk", "Varighet for neste-varsel", "Undertekststørrelse", "Undertekstfarge", "Undertekststil", "Undertekstforsinkelse", "Kosmisk skjermsparer", "Inaktivitetstid", "Lysbildeintervall", "Lysstyrke i hvilemodus", "Test skjermsparer nå", "Episodesjekk", "Spør etter episoder", "Dimmetid", "Maks bildebuffer på disk", "Tøm bildebuffer", "Logg ut", "Aktivert", "Deaktivert", "Standard", "←  Tilbake til kategorier",
	"Trykk på en knapp på DualShock 4 for å vekke"
};

// Danish (13):
const char *const STRINGS_DA[] = {
	"Hjem", "Opdag", "Bibliotek", "Søg", "Tilføjelser", "Indstillinger",
	"Vælg", "Tilbage", "Luk", "Annuller", "Bekræft", "Ryd", "Søg", "Slet", "Fjern", "Enter", "Mellemrum", "Slet", "Indstillinger",
	"Afspil", "Pause", "Afspil / Pause", "Spol", "Lydstyrke", "Lydløs", "Lyd og undertekster", "Undertekster", "Lyd", "Fra", "I videoen", "Ingen i denne video", "Indlæser…", "Buffrer…", "Sat på pause", "Afspilning mislykkedes", "NÆSTE", "Næste afsnit", "Afspil nu", "Afvis", "Ser du stadig med?", "Fortsæt med at se", "Stop og gennemse", "AKTIVITETSTJEK", "Pauseskærm starter snart", "Tryk ○ for at vælge en anden kilde",
	"I bibliotek", "+ Bibliotek", "Fjern fra bibl.", "Afspil trailer", "Sæson", "Afsnit", "Specials", "Instruktør", "Medvirkende", "Se mere", "Medvirkende & hold", "Du vil måske også synes om", "Vælg en strøm / torrent", "Vælg afsnit", "Sendt", "SPOILER-SLØRING",
	"Alle", "Film", "Serier", "Andet", "Sidst set", "Navn", "Mest sete", "Vælg alle", "Fravælg alle", "Slet valgte", "Ryd hele biblioteket", "Dit bibliotek er tomt", "Tilføj film og serier for at følge dem her", "Menu", "Fjern fra bibliotek",
	"Søg efter film, serier og skuespillere…", "Kun skuespillere og instruktører", "Alle titler", "Søgning ryddet", "Resultater for", "Ingen resultater fundet",
	"Sprog", "Konto og session", "Grænseflade, tema og layout", "Afspilning og undertekster", "Pauseskærm og dvale", "Lager og diskcache", "UI-skalering", "Rækkeskalering", "Opløsning og billedformat", "Farvetema", "Temastudie og farvehjul", "Tekstfarve", "Layout for detaljer", "Slør usete afsnit", "Videodekoder", "Afspil næste afsnit automatisk", "Varighed af næste-popup", "Undertekststørrelse", "Undertekstfarve", "Undertekststil", "Undertekstforsinkelse", "Kosmisk pauseskærm", "Inaktivitetstid", "Diasinterval", "Lysstyrke i dvale", "Test pauseskærm nu", "Afsnitspause-tjek", "Tjek efter afsnit", "Dæmpningstid", "Maks. billedcache", "Ryd billedcache", "Log ud", "Aktiveret", "Deaktiveret", "Standard", "←  Tilbage til kategorier",
	"Tryk på en knap på DualShock 4 for at vække"
};

// Finnish (14):
const char *const STRINGS_FI[] = {
	"Koti", "Löydä", "Kirjasto", "Haku", "Lisäosat", "Asetukset",
	"Valitse", "Takaisin", "Sulje", "Peruuta", "Vahvista", "Tyhjennä", "Hae", "Poista", "Poista", "Syötä", "Välilyönti", "Askelpalautin", "Valinnat",
	"Toista", "Tauko", "Toista / Tauko", "Kelaa", "Äänenvoimakkuus", "Mykistä", "Ääni ja tekstitys", "Tekstitys", "Ääni", "Pois", "Videossa", "Ei tässä videossa", "Ladataan…", "Puskuroidaan…", "Keskeytetty", "Toisto epäonnistui", "SEURAAVAKSI", "Seuraava jakso", "Toista nyt", "Ohita", "Katsotko vielä?", "Jatka katselua", "Lopeta ja selaa", "KATSELUTARKISTUS", "Avaruusnäytönsäästäjä käynnistyy pian", "Paina ○ valitaksesi toisen lähteen",
	"Kirjastossa", "+ Kirjasto", "Poista kirjastosta", "Katso traileri", "Kausi", "Jakso", "Erikoisjaksot", "Ohjaaja", "Näyttelijät", "Näytä lisää", "Näyttelijät ja tekijät", "Saatat pitää myös näistä", "Valitse suoratoisto / torrent", "Valitse jakso", "Esitetty", "JUONIPALJASTUSSUOJA",
	"Kaikki", "Elokuvat", "Sarjat", "Muut", "Viimeksi katsotut", "Nimi", "Katsotuimmat", "Valitse kaikki", "Poista valinnat", "Poista valitut", "Tyhjennä koko kirjasto", "Kirjastosi on tyhjä", "Lisää elokuvia ja sarjoja seurataksesi niitä täällä", "Valintavalikko", "Poista kirjastosta",
	"Hae elokuvia, sarjoja ja näyttelijöitä…", "Vain näyttelijät ja ohjaajat", "Kaikki nimikkeet", "Haku tyhjennetty", "Tulokset haulle", "Ei tuloksia",
	"Kieli", "Tili ja istunto", "Käyttöliittymä, teema ja asettelu", "Toisto ja tekstitykset", "Näytönsäästäjä ja lepotila", "Tallennustila ja välimuisti", "Käyttöliittymän skaalaus", "Rivien skaalaus", "Tarkkuus ja kuvasuhde", "Väriteema", "Teemastudio ja väripyörä", "Tekstin väri", "Tietosivun asettelu", "Sumenna katsomattomat jaksot", "Videodekooderi", "Automaattinen seuraava jakso", "Seuraava video -ilmoituksen kesto", "Tekstityksen koko", "Tekstityksen väri", "Tekstityksen tyyli", "Tekstityksen viive", "Kosminen näytönsäästäjä", "Joutoaika", "Kuvanvaihtoväli", "Lepotilan kirkkaus", "Testaa näytönsäästäjää", "Jaksotauon tarkistus", "Tarkista jaksojen jälkeen", "Himmennysviive", "Välimuistin enimmäiskoko", "Tyhjennä kuvavälimuisti", "Kirjaudu ulos", "Käytössä", "Pois käytöstä", "Oletus", "←  Takaisin kategorioihin",
	"Herätä painamalla mitä tahansa DualShock 4 -painiketta"
};

// Czech (15):
const char *const STRINGS_CS[] = {
	"Domů", "Objevovat", "Knihovna", "Hledat", "Doplňky", "Nastavení",
	"Vybrat", "Zpět", "Zavřít", "Zrušit", "Potvrdit", "Vymazat", "Hledat", "Smazat", "Odebrat", "Potvrdit", "Mezerník", "Smazat znak", "Možnosti",
	"Přehrát", "Pauza", "Přehrát / Pauza", "Posun", "Hlasitost", "Ztlumit", "Zvuk a titulky", "Titulky", "Zvuk", "Vypnuto", "Ve videu", "Žádné v tomto videu", "Načítání…", "Ukládání do vyrovnávací paměti…", "Pozastaveno", "Přehrávání selhalo", "DALŠÍ NA ŘADĚ", "Další epizoda", "Přehrát nyní", "Zavřít", "Stále se díváte?", "Pokračovat ve sledování", "Zastavit a procházet", "KONTROLA SLEDOVÁNÍ", "Vesmírný spořič obrazovky se brzy spustí", "Stiskněte ○ pro výběr jiného zdroje",
	"V knihovně", "+ Knihovna", "Odebrat z knihovny", "Přehrát trailer", "Řada", "Epizoda", "Speciály", "Režie", "Hrají", "Zobrazit více", "Herci a štáb", "Mohlo by se vám také líbit", "Vyberte stream / torrent", "Vybrat epizodu", "Vysíláno", "OCHRANA PROTI SPOILERŮM",
	"Vše", "Filmy", "Seriály", "Ostatní", "Naposledy sledované", "Název", "Nejsledovanější", "Vybrat vše", "Zrušit výběr", "Smazat vybrané", "Vymazat celou knihovnu", "Vaše knihovna je prázdná", "Přidejte si filmy a seriály pro jejich sledování", "Nabídka možností", "Odebrat z knihovny",
	"Hledat filmy, seriály a herce…", "Pouze herci a režiséři", "Všechny tituly", "Hledání vymazáno", "Výsledky pro", "Žádné výsledky",
	"Jazyk", "Účet a relace", "Rozhraní, motiv a rozvržení", "Přehrávání a titulky", "Spořič obrazovky a spánek", "Úložiště a mezipaměť", "Měřítko rozhraní", "Měřítko řádků", "Rozlišení a poměr stran", "Barevné schéma", "Studio motivů a barevný kruh", "Barva textu", "Rozvržení detailu", "Rozmazat nezhlédnuté epizody", "Dekodér videa", "Automaticky přehrát další", "Doba zobrazení další epizody", "Velikost titulků", "Barva titulků", "Styl titulků", "Zpoždění titulků", "Kosmický spořič obrazovky", "Doba nečinnosti", "Interval snímků", "Jas v režimu spánku", "Otestovat spořič nyní", "Kontrola při sledování", "Kontrola po epizodách", "Doba ztmavení", "Limit mezipaměti", "Vymazat mezipaměť obrázků", "Odhlásit se", "Zapnuto", "Vypnuto", "Výchozí", "←  Zpět na kategorie",
	"Stiskněte libovolné tlačítko na DualShock 4 pro probuzení"
};

// Hungarian (16):
const char *const STRINGS_HU[] = {
	"Főoldal", "Felfedezés", "Könyvtár", "Keresés", "Kiegészítők", "Beállítások",
	"Kiválasztás", "Vissza", "Bezárás", "Mégse", "Megerősítés", "Törlés", "Keresés", "Törlés", "Eltávolítás", "Bevitel", "Szóköz", "Törlés", "Opciók",
	"Lejátszás", "Szünet", "Lejátszás / Szünet", "Tekerés", "Hangerő", "Némítás", "Hang és felirat", "Feliratok", "Hang", "Ki", "A videóban", "Nincs ebben a videóban", "Betöltés…", "Pufferelés…", "Szüneteltetve", "Lejátszási hiba", "KÖVETKEZIK", "Következő rész", "Lejátszás most", "Elvetés", "Még mindig nézed?", "Megtekintés folytatása", "Leállítás és böngészés", "AKTIVITÁS ELLENŐRZÉSE", "Az űr képernyőkímélő hamarosan elindul", "Nyomj ○ gombot másik forrás választásához",
	"Könyvtárban", "+ Könyvtár", "Eltávolítás", "Előzetes", "Évad", "Epizód", "Különkiadások", "Rendező", "Szereplők", "Több mutatás", "Szereplők és stáb", "Ez is tetszhet", "Válassz streamet / torrentet", "Epizód választása", "Vetítve", "SPOILER HOMÁLYOSÍTÁS",
	"Összes", "Filmek", "Sorozatok", "Egyéb", "Legutóbb nézett", "Név", "Legtöbbet nézett", "Összes kijelölése", "Kijelölés megszüntetése", "Kijelöltek törlése", "Teljes könyvtár törlése", "A könyvtárad üres", "Adj hozzá filmeket és sorozatokat a követéshez", "Opciók menü", "Eltávolítás a könyvtárból",
	"Filmek, sorozatok és színészek keresése…", "Csak színészek és rendezők", "Minden cím", "Keresés törölve", "Találatok erre:", "Nincs találat",
	"Nyelv", "Fiók és munkamenet", "Felület, téma és elrendezés", "Lejátszás és feliratok", "Képernyőkímélő és alvó mód", "Tárhely és gyorsítótár", "Felület méretezése", "Sorok méretezése", "Felbontás és képarány", "Színséma", "Témastúdió és színkör", "Szövegszín", "Részletek oldal elrendezése", "Meg nem nézett részek homályosítása", "Videódekóder", "Következő rész automatikusan", "Következő rész ablak ideje", "Felirat mérete", "Felirat színe", "Felirat stílusa", "Felirat késleltetése", "Kozmikus képernyőkímélő", "Tétlenségi idő", "Képváltás ideje", "Alvó fényerő", "Képernyőkímélő tesztelése", "Epizódszünet-ellenőrzés", "Ellenőrzés részek után", "Elsötétítési idő", "Gyorsítótár korlátja", "Kép gyorsítótár ürítése", "Kijelentkezés", "Bekapcsolva", "Kikapcsolva", "Alapértelmezett", "←  Vissza a kategóriákhoz",
	"Nyomj meg bármely gombot a DualShock 4 kontrolleren"
};

// Romanian (17):
const char *const STRINGS_RO[] = {
	"Acasă", "Descoperă", "Bibliotecă", "Căutare", "Suplimente", "Setări",
	"Selectează", "Înapoi", "Închide", "Anulează", "Confirmă", "Șterge", "Caută", "Șterge", "Elimină", "Enter", "Spațiu", "Backspace", "Opțiuni",
	"Redare", "Pauză", "Redare / Pauză", "Derulare", "Volum", "Fără sunet", "Audio și subtitrări", "Subtitrări", "Audio", "Oprit", "În videoclip", "Niciuna în acest videoclip", "Se încarcă…", "Se încarcă în buffer…", "În pauză", "Eroare la redare", "URMEAZĂ", "Episodul următor", "Redă acum", "Ignoră", "Mai vizionezi?", "Continuă vizionarea", "Oprește și răsfoiește", "VERIFICARE ACTIVITATE", "Screensaverul cosmic pornește în curând", "Apasă ○ pentru a alege altă sursă",
	"În bibliotecă", "+ Bibliotecă", "Elimină din bibl.", "Vezi trailer", "Sezonul", "Episodul", "Speciale", "Regizor", "Distribuție", "Vezi mai mult", "Distribuție și echipă", "Ți-ar mai putea plăcea", "Selectează o sursă / torrent", "Selectează episodul", "Difuzat", "PROTECȚIE SPOILER",
	"Toate", "Filme", "Seriale", "Altele", "Vizionate recent", "Nume", "Cele mai vizionate", "Selectează tot", "Deselectează tot", "Șterge selecția", "Golește toată biblioteca", "Biblioteca ta este goală", "Adaugă filme și seriale pentru a le urmări aici", "Meniu opțiuni", "Elimină din bibliotecă",
	"Caută filme, seriale și actori…", "Doar actori și regizori", "Toate titlurile", "Căutare ștearsă", "Rezultate pentru", "Niciun rezultat găsit",
	"Limbă", "Cont și sesiune", "Interfață, temă și aspect", "Redare și subtitrări", "Screensaver și repaus", "Stocare și cache pe disc", "Scalare interfață", "Scalare rânduri", "Rezoluție și raport de aspect", "Schemă de culori", "Studio de teme și roată de culori", "Culoare text", "Aspect pagină detalii", "Estompează episoadele nevizionate", "Decodor video", "Redare automată episod următor", "Durată fereastră episod următor", "Dimensiune subtitrare", "Culoare subtitrare", "Stil subtitrare", "Întârziere subtitrare", "Screensaver cosmic", "Timp de inactivitate", "Interval schimbare imagini", "Luminozitate repaus", "Testează screensaverul acum", "Verificare pauză episoade", "Verifică după episoade", "Timp întunecare ecran", "Limită cache pe disc", "Golește cache-ul de imagini", "Deconectare", "Activat", "Dezactivat", "Implicit", "←  Înapoi la categorii",
	"Apasă orice buton de pe DualShock 4 pentru trezire"
};

// Greek (18):
const char *const STRINGS_EL[] = {
	"Αρχική", "Ανακαλύψτε", "Βιβλιοθήκη", "Αναζήτηση", "Πρόσθετα", "Ρυθμίσεις",
	"Επιλογή", "Πίσω", "Κλείσιμο", "Ακύρωση", "Επιβεβαίωση", "Καθαρισμός", "Αναζήτηση", "Διαγραφή", "Αφαίρεση", "Εισαγωγή", "Κενό", "Διαγραφή", "Επιλογές",
	"Αναπαραγωγή", "Παύση", "Αναπαραγωγή / Παύση", "Μετακίνηση", "Ένταση", "Σίγαση", "Ήχος & υπότιτλοι", "Υπότιτλοι", "Ήχος", "Ανενεργό", "Στο βίντεο", "Κανένα σε αυτό το βίντεο", "Φόρτωση…", "Αποθήκευση στην προσωρινή μνήμη…", "Σε παύση", "Αποτυχία αναπαραγωγής", "ΣΤΗ ΣΥΝΕΧΕΙΑ", "Επόμενο επεισόδιο", "Αναπαραγωγή τώρα", "Απόρριψη", "Βλέπετε ακόμα;", "Συνέχεια προβολής", "Διακοπή & περιήγηση", "ΕΛΕΓΧΟΣ ΠΑΡΑΚΟΛΟΥΘΗΣΗΣ", "Η προφύλαξη οθόνης ξεκινά σύντομα", "Πατήστε ○ για επιλογή άλλης πηγής",
	"Στη βιβλιοθήκη", "+ Βιβλιοθήκη", "Αφαίρεση", "Τρέιλερ", "Σεζόν", "Επεισόδιο", "Αφιερώματα", "Σκηνοθεσία", "Ηθοποιοί", "Περισσότερα", "Συντελεστές", "Μπορεί επίσης να σας αρέσουν", "Επιλέξτε πηγή / torrent", "Επιλογή επεισοδίου", "Προβλήθηκε", "ΘΟΛΩΜΑ SPOILER",
	"Όλα", "Ταινίες", "Σειρές", "Άλλα", "Πρόσφατα", "Όνομα", "Περισσότερες προβολές", "Επιλογή όλων", "Αποεπιλογή όλων", "Διαγραφή επιλεγμένων", "Εκκαθάριση βιβλιοθήκης", "Η βιβλιοθήκη σας είναι κενή", "Προσθέστε ταινίες και σειρές για να τις βρίσκετε εδώ", "Μενού επιλογών", "Αφαίρεση από τη βιβλιοθήκη",
	"Αναζήτηση ταινιών, σειρών & ηθοποιών…", "Μόνο ηθοποιοί & σκηνοθέτες", "Όλοι οι τίτλοι", "Η αναζήτηση καθαρίστηκε", "Αποτελέσματα για", "Δεν βρέθηκαν αποτελέσματα",
	"Γλώσσα", "Λογαριασμός & συνεδρία", "Διεπαφή, θέμα & διάταξη", "Αναπαραγωγή & υπότιτλοι", "Προφύλαξη οθόνης & αναμονή", "Αποθήκευση & προσωρινή μνήμη", "Κλίμακα διεπαφής", "Κλίμακα σειρών", "Ανάλυση & αναλογία οθόνης", "Χρωματικό θέμα", "Στούντιο θεμάτων & τροχός χρωμάτων", "Χρώμα κειμένου", "Διάταξη λεπτομερειών", "Θόλωμα μη ειδωμένων επεισοδίων", "Αποκωδικοποιητής βίντεο", "Αυτόματη αναπαραγωγή επόμενου", "Διάρκεια ειδοποίησης επόμενου", "Μέγεθος υποτίτλων", "Χρώμα υποτίτλων", "Στυλ υποτίτλων", "Καθυστέρηση υποτίτλων", "Κοσμική προφύλαξη οθόνης", "Χρόνος αδράνειας", "Διάστημα εναλλαγής", "Φωτεινότητα αναμονής", "Δοκιμή προφύλαξης οθόνης", "Έλεγχος συνεχούς προβολής", "Έλεγχος μετά από επεισόδια", "Χρόνος μείωσης φωτεινότητας", "Όριο μνήμης cache", "Εκκαθάριση cache εικόνων", "Αποσύνδεση", "Ενεργό", "Ανενεργό", "Προεπιλογή", "←  Πίσω στις κατηγορίες",
	"Πατήστε οποιοδήποτε κουμπί στο DualShock 4"
};

// Japanese (19):
const char *const STRINGS_JA[] = {
	"ホーム", "見つける", "ライブラリ", "検索", "アドオン", "設定",
	"選択", "戻る", "閉じる", "キャンセル", "決定", "クリア", "検索", "削除", "解除", "確定", "スペース", "一文字削除", "オプション",
	"再生", "一時停止", "再生 / 一時停止", "シーク", "音量", "消音", "音声と言語字幕", "字幕", "音声", "オフ", "映像内に内蔵", "内蔵字幕なし", "読み込み中…", "バッファ中…", "一時停止中", "再生できませんでした", "次はこれ", "次のエピソード", "今すぐ再生", "閉じる", "まだ視聴していますか？", "視聴を続ける", "停止して一覧へ戻る", "連続視聴確認", "省電力ギャラクシースクリーンセーバーが起動します", "○ボタンで別の配信ストリームを選択",
	"ライブラリ登録中", "+ ライブラリ", "ライブラリから削除", "予告編を見る", "シーズン", "エピソード", "特別編", "監督", "キャスト", "詳細を見る", "出演・スタッフ", "おすすめの作品", "ストリーム / トレントを選択", "エピソードを選択", "公開日", "ネタバレ防止ぼかし",
	"すべて", "映画", "ドラマ・アニメ", "その他", "最近再生した順", "タイトル順", "再生回数順", "すべて選択", "選択解除", "選択した項目を削除", "ライブラリを全消去", "ライブラリは空です", "映画やドラマを追加してここでチェックしましょう", "操作メニュー", "ライブラリから削除",
	"映画、ドラマ、アニメ、俳優を検索…", "出演・監督のみ", "すべてのタイトル", "検索をクリアしました", "検索結果:", "見つかりませんでした",
	"表示言語", "アカウントとセッション", "画面・テーマ・配置", "再生・字幕設定", "スクリーンセーバー・自動スリープ", "ストレージと画像キャッシュ", "UI表示倍率", "作品行の拡大率", "解像度と画面比率", "カラーテーマ", "カラーパレット・独自テーマ作成", "文字の色", "作品詳細画面の配置", "未視聴話の画像をぼかす", "映像デコーダー", "次の話を自動再生", "次話予告の表示時間", "字幕の大きさ", "字幕の色", "字幕スタイル", "字幕のタイミング微調整", "星空スクリーンセーバー", "待機時間", "写真切り替え間隔", "スリープ時の明るさ", "今すぐスクリーンセーバーをテスト", "連続視聴の一時停止確認", "確認する話数間隔", "画面減光までの時間", "画像キャッシュ容量制限", "画像キャッシュを消去", "サインアウト", "有効", "無効", "標準設定", "←  設定カテゴリーへ戻る",
	"DualShock 4のいずれかのボタンを押すと復帰します"
};

// Korean (20):
const char *const STRINGS_KO[] = {
	"홈", "탐색", "라이브러리", "검색", "애드온", "설정",
	"선택", "뒤로", "닫기", "취소", "확인", "지우기", "검색", "삭제", "제거", "입력", "공백", "백스페이스", "옵션",
	"재생", "일시정지", "재생 / 일시정지", "탐색", "볼륨", "음소거", "오디오 및 자막", "자막", "오디오", "꺼짐", "비디오 내장", "내장 자막 없음", "불러오는 중…", "버퍼링 중…", "일시정지됨", "스트림 재생 실패", "다음 재생", "다음 에피소드", "지금 재생", "닫기", "계속 시청하시겠습니까?", "계속 시청하기", "중지 및 둘러보기", "시청 확인", "우주 화면 보호기가 곧 시작됩니다", "다른 스트림을 선택하려면 ○ 버튼을 누르세요",
	"라이브러리에 있음", "+ 라이브러리", "라이브러리에서 제거", "예고편 재생", "시즌", "에피소드", "스페셜", "감독", "출연진", "더 보기", "출연진 및 제작진", "추천 작품", "스트림 / 토렌트 선택", "에피소드 선택", "방영일", "스포일러 블러",
	"전체", "영화", "시리즈", "기타", "최근 시청순", "이름순", "최다 시청순", "전체 선택", "선택 해제", "선택 항목 삭제", "라이브러리 전체 비우기", "라이브러리가 비어 있습니다", "영화와 시리즈를 추가하여 이곳에서 관리하세요", "옵션 메뉴", "라이브러리에서 제거",
	"영화, 시리즈, 배우 검색…", "배우 및 감독만", "모든 작품 및 제작진", "검색 지워짐", "검색 결과:", "결과를 찾을 수 없습니다",
	"언어", "계정 및 세션", "인터페이스, 테마 및 레이아웃", "재생 및 자막", "화면 보호기 및 시청 확인", "저장소 및 이미지 캐시", "UI 크기 비율", "홈 행 크기", "디스플레이 해상도 및 화면비", "색상 테마", "커스텀 테마 및 컬러 휠 스튜디오", "앱 텍스트 색상", "상세 페이지 레이아웃", "미시청 에피소드 썸네일 흐리게", "비디오 디코더", "다음 에피소드 자동 재생", "다음 비디오 팝업 시간", "자막 크기", "자막 색상", "자막 스타일", "자막 싱크 조절", "우주 화면 보호기", "유휴 대기 시간", "슬라이드 전환 간격", "절전 밝기", "지금 화면 보호기 테스트", "연속 시청 일시정지 확인", "확인 에피소드 간격", "화면 어두워짐 시간", "최대 디스크 캐시", "이미지 캐시 비우기", "로그아웃", "켜짐", "꺼짐", "기본값", "←  설정 카테고리로 돌아가기",
	"깨우려면 DualShock 4의 아무 버튼이나 누르세요"
};

// Simplified Chinese (21):
const char *const STRINGS_ZH_CN[] = {
	"首页", "发现", "媒体库", "搜索", "插件", "设置",
	"选择", "返回", "关闭", "取消", "确认", "清空", "搜索", "删除", "移除", "确定", "空格", "退格", "选项",
	"播放", "暂停", "播放 / 暂停", "快进快退", "音量", "静音", "音频与字幕", "字幕", "音频", "关闭", "封装于视频内", "此视频无内置字幕", "加载中…", "缓冲中…", "已暂停", "播放失败", "即将播放", "下一集", "立即播放", "忽略", "您还在观看吗？", "继续观看", "停止并浏览", "连续观看提醒", "低亮度星系屏保即将启动", "按 ○ 键选择其他视频源",
	"已在媒体库", "+ 加入媒体库", "移出媒体库", "播放预告片", "季", "集", "特别篇", "导演", "演员阵容", "查看更多", "演职员表", "猜你喜欢", "请选择视频源 / 种子", "选择剧集", "首播时间", "剧透保护模糊",
	"全部", "电影", "剧集", "其他", "最近观看", "名称", "观看次数", "全选", "取消全选", "删除所选", "清空整个媒体库", "您的媒体库是空的", "将喜欢的影视内容加入媒体库以便追踪", "选项菜单", "从媒体库中移除",
	"搜索电影、电视剧、演员…", "仅演员与导演", "所有内容", "已清空搜索", "搜索结果：", "未找到匹配内容",
	"界面语言", "账户与登录", "界面、色彩主题与布局", "播放与字幕设置", "屏幕保护与观看暂停", "存储与图片磁盘缓存", "界面缩放比例", "卡片行大小比例", "显示分辨率与画面比例", "色彩主题方案", "自定义主题与调色盘工坊", "全局文本颜色", "详情页排版布局", "未观看剧集缩略图防剧透模糊", "视频硬件/软件解码器", "自动连播下一集", "下集倒计时弹窗时长", "字幕字体大小", "字幕字体颜色", "字幕描边与背景风格", "字幕同步微调", "宇宙深空屏保", "空闲启动时间", "幻灯片切换间隔", "屏保暗度", "立即测试屏幕保护", "连续观看防疲劳检查", "触发检查的集数", "变暗等待时间", "磁盘图片缓存上限", "清空图片缓存", "退出登录", "开启", "关闭", "默认", "←  返回设置分类",
	"按 DualShock 4 手柄任意键唤醒系统"
};

// Traditional Chinese (22):
const char *const STRINGS_ZH_TW[] = {
	"首頁", "探索", "媒體庫", "搜尋", "附加元件", "設定",
	"選擇", "返回", "關閉", "取消", "確認", "清除", "搜尋", "刪除", "移除", "確定", "空白鍵", "倒退鍵", "選項",
	"播放", "暫停", "播放 / 暫停", "快轉倒轉", "音量", "靜音", "音訊與字幕", "字幕", "音訊", "關閉", "內嵌於影片", "此影片無內嵌字幕", "載入中…", "緩衝中…", "已暫停", "無法播放串流", "即將播放", "下一集", "立即播放", "略過", "您還在觀看嗎？", "繼續觀看", "停止並瀏覽", "連續觀看確認", "低亮度星系螢幕保護程式即將啟動", "按 ○ 鍵選擇其他串流來源",
	"已在媒體庫", "+ 加入媒體庫", "移出媒體庫", "播放預告片", "季", "集", "特別篇", "導演", "演員陣容", "查看更多", "演職員表", "您可能也喜歡", "選擇串流 / 種子", "選擇劇集", "首播日期", "防劇透模糊",
	"全部", "電影", "影集", "其他", "最近觀看", "名稱", "觀看次數", "全選", "取消全選", "刪除所選", "清空整個媒體庫", "您的媒體庫是空的", "將電影與影集加入媒體庫以在此追蹤", "選項選單", "從媒體庫移除",
	"搜尋電影、影集與演員…", "僅演員與導演", "所有標題與人員", "已清除搜尋", "搜尋結果：", "找不到符合結果",
	"語言", "帳戶與工作階段", "介面、主題與版面", "播放與字幕", "螢幕保護與觀看確認", "儲存空間與快取", "介面縮放比例", "首頁列縮放", "顯示解析度與長寬比", "色彩主題", "自訂主題與色輪工坊", "全域文字顏色", "詳情頁版面配置", "模糊未觀看劇集預覽圖", "影片解碼器", "自動播放下一集", "下集預告彈窗秒數", "字幕大小", "字幕顏色", "字幕樣式", "字幕延遲調整", "宇宙星空螢幕保護", "閒置啟動時間", "投影片切換間隔", "休眠亮度", "立即測試螢幕保護", "連續觀看暫停檢查", "檢查集數間隔", "畫面變暗時間", "磁碟快取上限", "清除圖片快取", "登出", "啟用", "停用", "預設", "←  返回設定分類",
	"按 DualShock 4 控制器任意鍵喚醒"
};

// Arabic (23):
const char *const STRINGS_AR[] = {
	"الرئيسية", "استكشاف", "المكتبة", "بحث", "الإضافات", "الإعدادات",
	"اختيار", "رجوع", "إغلاق", "إلغاء", "تأكيد", "مسح", "بحث", "حذف", "إزالة", "إدخال", "مسافة", "حذف حرف", "خيارات",
	"تشغيل", "إيقاف مؤقت", "تشغيل / إيقاف", "تقديم/ترجيع", "مستوى الصوت", "كتم الصوت", "الصوت والترجمة", "الترجمة", "الصوت", "إيقاف", "مدمج في الفيديو", "لا يوجد في هذا الفيديو", "جاري التحميل…", "جاري التخزين المؤقت…", "متوقف مؤقتاً", "فشل تشغيل البث", "التالي", "الحلقة التالية", "تشغيل الآن", "تجاهل", "هل ما زلت تشاهد؟", "متابعة المشاهدة", "إيقاف وتصفح", "التحقق من المشاهدة", "ستبدأ شاشة التوقف الفضائية قريباً", "اضغط ○ لاختيار مصدر آخر",
	"في المكتبة", "+ المكتبة", "إزالة من المكتبة", "تشغيل الإعلان", "الموسم", "الحلقة", "حلقات خاصة", "المخرج", "طاقم التمثيل", "عرض المزيد", "طاقم التمثيل والعمل", "قد يعجبك أيضاً", "اختر مصدراً / تورنت", "اختر حلقة", "تاريخ العرض", "تمويه حرق الأحداث",
	"الكل", "أفلام", "مسلسلات", "أخرى", "شوهد مؤخراً", "الاسم", "الأكثر مشاهدة", "تحديد الكل", "إلغاء تحديد الكل", "حذف المحدد", "مسح المكتبة بالكامل", "مكتبتك فارغة", "أضف الأفلام والمسلسلات لمتابعتها هنا", "قائمة الخيارات", "إزالة من المكتبة",
	"ابحث عن أفلام ومسلسلات وممثلين…", "الممثلون والمخرجون فقط", "جميع العناوين", "تم مسح البحث", "نتائج البحث عن", "لم يتم العثور على نتائج",
	"اللغة", "الحساب والجلسة", "الواجهة والمظهر والتخطيط", "التشغيل والترجمة", "شاشة التوقف والراحة", "التخزين وذاكرة الصور", "مقياس الواجهة", "مقياس الصفوف", "الدقة ونسبة العرض", "نظام الألوان", "استوديو السمات وعجلة الألوان", "لون النص", "تخطيط صفحة التفاصيل", "تمويه الحلقات غير المشاهدة", "معالج الفيديو", "تشغيل تلقائي للحلقة التالية", "مدة إشعار الفيديو التالي", "حجم الترجمة", "لون الترجمة", "نمط الترجمة", "تأخير الترجمة", "شاشة التوقف الكونية", "مهلة الخمول", "فاصل تبديل الصور", "سطوع السكون", "اختبار شاشة التوقف الآن", "التحقق من استمرار المشاهدة", "التحقق بعد عدد حلقات", "مهلة تعتيم الشاشة", "الحد الأقصى لذاكرة التخزين", "مسح ذاكرة الصور", "تسجيل الخروج", "مفعّل", "معطّل", "افتراضي", "←  العودة إلى فئات الإعدادات",
	"اضغط على أي زر في وحدة تحكم DualShock 4 للإيقاظ"
};

// Hebrew (24):
const char *const STRINGS_HE[] = {
	"בית", "גילוי", "ספרייה", "חיפוש", "תוספים", "הגדרות",
	"בחר", "חזור", "סגור", "ביטול", "אישור", "נקה", "חפש", "מחק", "הסר", "אנטר", "רווח", "מחיקה", "אפשרויות",
	"נגן", "השהה", "נגן / השהה", "דילוג", "עוצמת שמע", "השתק", "שמע וכתוביות", "כתוביות", "שמע", "כבוי", "מובנה בווידאו", "אין בווידאו זה", "טוען…", "אוגר…", "מושהה", "הפעלת הזרם נכשלה", "הבא בתור", "הפרק הבא", "נגן עכשיו", "סגור", "עדיין צופים?", "המשך צפייה", "עצור ודפדף", "בדיקת צפייה", "שומר המסך יופעל בקרוב", "לחץ ○ לבחירת מקור אחר",
	"בספרייה", "+ ספרייה", "הסר מהספרייה", "נגן טריילר", "עונה", "פרק", "ספיישלים", "במאי", "שחקנים", "הצג עוד", "צוות ושחקנים", "אולי תאהבו גם", "בחר מקור / טורנט", "בחר פרק", "שודר", "טשטוש ספוילרים",
	"הכל", "סרטים", "סדרות", "אחר", "נצפו לאחרונה", "שם", "הנצפים ביותר", "בחר הכל", "בטל בחירה", "מחק נבחרים", "נקה את כל הספרייה", "הספרייה שלך ריקה", "הוסף סרטים וסדרות כדי לעקוב אחריהם כאן", "תפריט אפשרויות", "הסר מהספרייה",
	"חפש סרטים, סדרות ושחקנים…", "שחקנים ובמאים בלבד", "כל הכותרים", "החיפוש נוקה", "תוצאות עבור", "לא נמצאו תוצאות",
	"שפה", "חשבון והפעלה", "ממשק, ערכת נושא ופריסה", "נגינה וכתוביות", "שומר מסך ומצב שינה", "אחסון ומטמון", "קנה מידה לממשק", "קנה מידה לשורות", "רזולוציה ויחס תצוגה", "ערכת צבעים", "סטודיו לעיצוב וגלגל צבעים", "צבע טקסט", "פריסת עמוד פרטים", "טשטש פרקים שלא נצפו", "מפענח וידאו", "ניגון אוטומטי של הפרק הבא", "משך חלונית הפרק הבא", "גודל כתוביות", "צבע כתוביות", "סגנון כתוביות", "השהיית כתוביות", "שומר מסך קוסמי", "זמן חוסר פעילות", "מרווח החלפת תמונות", "בהירות שינה", "בדוק שומר מסך כעת", "בדיקת צפייה רציפה", "בדוק לאחר פרקים", "זמן עמעום מסך", "מגבלת מטמון בדיסק", "נקה מטמון תמונות", "התנתק", "מופעל", "מושבת", "ברירת מחדל", "←  חזרה לקטגוריות",
	"לחץ על כפתור כלשהו ב-DualShock 4 להתעוררות"
};

// Hindi (25):
const char *const STRINGS_HI[] = {
	"होम", "डिस्कवर", "लाइब्रेरी", "खोजें", "ऐड-ऑन", "सेटिंग्स",
	"चुनें", "वापस", "बंद करें", "रद्द करें", "पुष्टि करें", "साफ़ करें", "खोजें", "हटाएं", "निकालें", "एंटर", "स्पेस", "बैकस्पेस", "विकल्प",
	"चलाएं", "रोकें", "चलाएं / रोकें", "सीक", "वॉल्यूम", "म्यूट", "ऑडियो और सबटाइटल", "सबटाइटल", "ऑडियो", "बंद", "वीडियो में शामिल", "इस वीडियो में कोई नहीं", "लोड हो रहा है…", "बफ़र हो रहा है…", "रुका हुआ", "स्ट्रीम चलाने में विफल", "अगला", "अगला एपिसोड", "अभी चलाएं", "खारिज करें", "क्या आप अभी भी देख रहे हैं?", "देखना जारी रखें", "रोकें और ब्राउज़ करें", "देखने की जाँच", "स्पेस स्क्रीनसेवर जल्द ही शुरू होगा", "दूसरी स्ट्रीम चुनने के लिए ○ दबाएं",
	"लाइब्रेरी में", "+ लाइब्रेरी", "लाइब्रेरी से हटाएं", "ट्रेलर चलाएं", "सीज़न", "एपिसोड", "स्पेशल", "निर्देशक", "कलाकार", "और देखें", "कलाकार और क्रू", "आपको यह भी पसंद आ सकता है", "स्ट्रीम / टोरेंट चुनें", "एपिसोड चुनें", "प्रसारित", "स्पॉइलर ब्लर",
	"सभी", "फ़िल्में", "सीरीज़", "अन्य", "हाल ही में देखे गए", "नाम", "सबसे ज़्यादा देखे गए", "सभी चुनें", "चयन हटाएं", "चुने गए हटाएं", "पूरी लाइब्रेरी साफ़ करें", "आपकी लाइब्रेरी खाली है", "ट्रैक करने के लिए फ़िल्में और सीरीज़ यहाँ जोड़ें", "विकल्प मेनू", "लाइब्रेरी से निकालें",
	"फ़िल्में, सीरीज़ और कलाकार खोजें…", "केवल कलाकार और निर्देशक", "सभी शीर्षक", "खोज साफ़ की गई", "इसके लिए परिणाम:", "कोई परिणाम नहीं मिला",
	"भाषा", "खाता और सत्र", "इंटरफ़ेस, थीम और लेआउट", "प्लेबैक और सबटाइटल", "स्क्रीनसेवर और स्लीप", "स्टोरेज और डिस्क कैश", "UI स्केल", "होम पंक्ति स्केल", "डिस्प्ले रेज़ोल्यूशन और अनुपात", "रंग थीम", "कस्टम थीम और कलर व्हील स्टूडियो", "टेक्स्ट का रंग", "विवरण पेज लेआउट", "अनदेखे एपिसोड धुंधले करें", "वीडियो डिकोडर", "अगला एपिसोड ऑटोप्ले", "अगला वीडियो पॉपअप समय", "सबटाइटल आकार", "सबटाइटल रंग", "सबटाइटल शैली", "सबटाइटल देरी", "कॉस्मिक स्क्रीनसेवर", "निष्क्रिय समय", "स्लाइड बदलने का अंतराल", "स्लीप ब्राइटनेस", "अभी स्क्रीनसेवर टेस्ट करें", "एपिसोड पॉज़ जाँच", "एपिसोड के बाद पूछें", "स्क्रीन डिम समय", "अधिकतम डिस्क कैश", "इमेज कैश साफ़ करें", "साइन आउट", "सक्षम", "अक्षम", "डिफ़ॉल्ट", "←  सेटिंग्स श्रेणियों पर वापस जाएं",
	"जगाने के लिए DualShock 4 पर कोई भी बटन दबाएं"
};

// Indonesian (26):
const char *const STRINGS_ID[] = {
	"Beranda", "Jelajahi", "Pustaka", "Cari", "Add-on", "Pengaturan",
	"Pilih", "Kembali", "Tutup", "Batal", "Konfirmasi", "Hapus", "Cari", "Hapus", "Singkirkan", "Enter", "Spasi", "Backspace", "Opsi",
	"Putar", "Jeda", "Putar / Jeda", "Geser", "Volume", "Bisu", "Audio & terjemahan", "Terjemahan", "Audio", "Mati", "Di dalam video", "Tidak ada di video ini", "Memuat…", "Memuat buffer…", "Dijeda", "Gagal memutar tayangan", "BERIKUTNYA", "Episode Berikutnya", "Putar Sekarang", "Tutup", "Masih menonton?", "Lanjutkan Menonton", "Berhenti & Jelajahi", "CEK AKTIVITAS", "Screensaver galaksi akan segera dimulai", "Tekan ○ untuk memilih sumber lain",
	"Di pustaka", "+ Pustaka", "Hapus dari Pustaka", "Putar Trailer", "Musim", "Episode", "Spesial", "Sutradara", "Pemeran", "Lihat Lainnya", "Pemeran & Kru", "Anda Mungkin Juga Suka", "Pilih Sumber / Torrent", "Pilih Episode", "Ditayangkan", "BLUR SPOILER",
	"Semua", "Film", "Serial", "Lainnya", "Terakhir ditonton", "Nama", "Paling sering ditonton", "Pilih Semua", "Batalkan Pilihan", "Hapus Pilihan", "Kosongkan Seluruh Pustaka", "Pustaka Anda kosong", "Tambahkan film dan serial untuk melacaknya di sini", "Menu Opsi", "Hapus dari Pustaka",
	"Cari film, serial & aktor…", "Hanya aktor & sutradara", "Semua judul", "Pencarian dihapus", "Hasil untuk", "Tidak ada hasil ditemukan",
	"Bahasa", "Akun & Sesi", "Antarmuka, Tema & Tata Letak", "Pemutaran & Terjemahan", "Screensaver & Mode Tidur", "Penyimpanan & Cache Disk", "Skala UI", "Skala baris beranda", "Resolusi & rasio layar", "Skema warna & tema", "Studio tema & roda warna", "Warna teks aplikasi", "Tata letak halaman detail", "Buramkan episode belum ditonton", "Dekoder video", "Putar otomatis episode berikutnya", "Durasi popup video berikutnya", "Ukuran terjemahan", "Warna teks terjemahan", "Gaya terjemahan", "Penundaan terjemahan", "Screensaver kosmik", "Batas waktu diam", "Interval ganti gambar", "Kecerahan tidur", "Uji Screensaver Sekarang", "Pemeriksaan jeda episode", "Periksa setelah episode", "Waktu redup layar", "Batas cache gambar disk", "Bersihkan Cache Gambar", "Keluar", "Aktif", "Nonaktif", "Bawaan", "←  Kembali ke Kategori Pengaturan",
	"Tekan tombol apa saja pada DualShock 4 untuk membangunkan"
};

// Vietnamese (27):
const char *const STRINGS_VI[] = {
	"Trang chủ", "Khám phá", "Thư viện", "Tìm kiếm", "Tiện ích", "Cài đặt",
	"Chọn", "Quay lại", "Đóng", "Hủy", "Xác nhận", "Xóa", "Tìm", "Xóa", "Gỡ bỏ", "Nhập", "Dấu cách", "Xóa lùi", "Tùy chọn",
	"Phát", "Tạm dừng", "Phát / Tạm dừng", "Tua", "Âm lượng", "Tắt tiếng", "Âm thanh & phụ đề", "Phụ đề", "Âm thanh", "Tắt", "Trong video", "Không có trong video này", "Đang tải…", "Đang đệm…", "Đã tạm dừng", "Không thể phát luồng", "TIẾP THEO", "Tập tiếp theo", "Phát ngay", "Bỏ qua", "Bạn vẫn đang xem chứ?", "Tiếp tục xem", "Dừng & Duyệt", "KIỂM TRA XEM", "Trình bảo vệ màn hình vũ trụ sắp bật", "Nhấn ○ để chọn nguồn phát khác",
	"Trong thư viện", "+ Thư viện", "Xóa khỏi thư viện", "Xem Trailer", "Mùa", "Tập", "Đặc biệt", "Đạo diễn", "Diễn viên", "Xem thêm", "Diễn viên & Đoàn phim", "Có thể bạn cũng thích", "Chọn nguồn phát / Torrent", "Chọn tập", "Phát sóng", "LÀM MỜ SPOILER",
	"Tất cả", "Phim lẻ", "Phim bộ", "Khác", "Xem gần đây", "Tên", "Xem nhiều nhất", "Chọn tất cả", "Bỏ chọn tất cả", "Xóa mục đã chọn", "Xóa toàn bộ thư viện", "Thư viện của bạn đang trống", "Thêm phim lẻ và phim bộ vào thư viện để theo dõi tại đây", "Menu Tùy chọn", "Xóa khỏi Thư viện",
	"Tìm phim lẻ, phim bộ & diễn viên…", "Chỉ diễn viên & đạo diễn", "Tất cả tiêu đề", "Đã xóa tìm kiếm", "Kết quả cho", "Không tìm thấy kết quả",
	"Ngôn ngữ", "Tài khoản & Phiên", "Giao diện, Chủ đề & Bố cục", "Phát lại & Phụ đề", "Bảo vệ màn hình & Nghỉ", "Bộ nhớ & Đệm đĩa", "Tỷ lệ giao diện", "Tỷ lệ hàng trang chủ", "Độ phân giải & tỷ lệ khung hình", "Bảng màu & chủ đề", "Xưởng chủ đề & vòng tròn màu", "Màu chữ ứng dụng", "Bố cục trang chi tiết", "Làm mờ tập chưa xem", "Bộ giải mã video", "Tự động phát tập tiếp theo", "Thời gian hiện thông báo tập kế", "Cỡ chữ phụ đề", "Màu chữ phụ đề", "Kiểu phụ đề", "Độ trễ phụ đề", "Bảo vệ màn hình vũ trụ", "Thời gian chờ nghỉ", "Chu kỳ đổi ảnh", "Độ sáng khi ngủ", "Thử Bảo vệ màn hình ngay", "Kiểm tra tạm dừng tập", "Hỏi sau số tập", "Thời gian làm tối màn hình", "Giới hạn bộ nhớ đệm", "Xóa bộ nhớ đệm ảnh", "Đăng xuất", "Bật", "Tắt", "Mặc định", "←  Quay lại danh mục cài đặt",
	"Nhấn nút bất kỳ trên DualShock 4 để đánh thức"
};

const char *const *const ALL_DICTS[LANG_COUNT] = {
	STRINGS_EN,    // 0: en
	STRINGS_ES,    // 1: es
	STRINGS_FR,    // 2: fr
	STRINGS_DE,    // 3: de
	STRINGS_IT,    // 4: it
	STRINGS_PT_BR, // 5: pt_BR
	STRINGS_PT_PT, // 6: pt_PT
	STRINGS_RU,    // 7: ru
	STRINGS_PL,    // 8: pl
	STRINGS_TR,    // 9: tr
	STRINGS_NL,    // 10: nl
	STRINGS_SV,    // 11: sv
	STRINGS_NO,    // 12: no
	STRINGS_DA,    // 13: da
	STRINGS_FI,    // 14: fi
	STRINGS_CS,    // 15: cs
	STRINGS_HU,    // 16: hu
	STRINGS_RO,    // 17: ro
	STRINGS_EL,    // 18: el
	STRINGS_JA,    // 19: ja
	STRINGS_KO,    // 20: ko
	STRINGS_ZH_CN, // 21: zh_CN
	STRINGS_ZH_TW, // 22: zh_TW
	STRINGS_AR,    // 23: ar
	STRINGS_HE,    // 24: he
	STRINGS_HI,    // 25: hi
	STRINGS_ID,    // 26: id
	STRINGS_VI     // 27: vi
};

// Extra common UI phrases mapped to StringId or localized equivalents
struct ExtraPhrase {
	const char *en;
	StringId mapped_id;
};

const ExtraPhrase EXTRA_EXACT[] = {
	{ "App Language", StringId::LANGUAGE },
	{ "App Language & Translations", StringId::LANGUAGE },
	{ "Active Language", StringId::LANGUAGE },
	{ "Language (Idioma / Langue / Sprache)", StringId::LANGUAGE },
	{ "App UI scale", StringId::UI_SCALE },
	{ "Home screen scale", StringId::HOME_ROW_SCALE },
	{ "Color scheme & theme (15 prebuilt + 5 custom)", StringId::COLOR_SCHEME },
	{ "Color scheme & theme (10 Themes)", StringId::COLOR_SCHEME },
	{ "Global text color", StringId::APP_TEXT_COLOR },
	{ "Sign out of Stremio", StringId::SIGN_OUT },
	{ "Subtitle style & border", StringId::SUBTITLE_STYLE },
	{ "Subtitle timing delay", StringId::SUBTITLE_DELAY },
	{ "Weekly online wallpaper screensaver", StringId::SCREENSAVER_ENABLE },
	{ "Screensaver image brightness", StringId::SLEEP_BRIGHTNESS },
	{ "Test Screensaver Now", StringId::TEST_SCREENSAVER },
	{ "Test 'Still Watching?' Prompt", StringId::ARE_YOU_STILL_WATCHING },
	{ "Clear image disk cache", StringId::PURGE_IMAGE_CACHE },
	{ "Enabled", StringId::ENABLED },
	{ "Disabled", StringId::DISABLED },
	{ "Recent", StringId::SORT_LAST_WATCHED },
	{ "A-Z", StringId::SORT_NAME },
	{ "Most watched", StringId::SORT_TIMES_WATCHED },
	{ "Continue watching", StringId::CONTINUE_WATCHING },
	{ "Continue Watching", StringId::CONTINUE_WATCHING },
	{ "Streams & Torrents", StringId::SELECT_STREAM },
	{ "Select a Stream / Torrent", StringId::SELECT_STREAM },
	{ "Watch / Streams", StringId::SELECT_STREAM },
	{ "Streams", StringId::SELECT_STREAM },
	{ "All Addons", StringId::ALL },
	{ "All Sources", StringId::ALL },
	{ "All Types", StringId::ALL },
	{ "+ Add to Library", StringId::ADD_LIBRARY },
	{ "\xE2\x9C\x93 In Library", StringId::IN_LIBRARY },
	{ "In Library", StringId::IN_LIBRARY },
	{ "Remove from library", StringId::REMOVE_FROM_LIBRARY },
	{ "Remove from Library", StringId::REMOVE_FROM_LIBRARY },
	{ "Delete Entire Library", StringId::DELETE_ENTIRE_LIBRARY },
	{ "Clear Entire Library", StringId::DELETE_ENTIRE_LIBRARY },
	{ "Yes, Delete Entire Library", StringId::DELETE_ENTIRE_LIBRARY },
	{ "Play / Pause", StringId::PLAY_PAUSE },
	{ "Audio & Subtitles", StringId::AUDIO_AND_SUBS },
	{ "Subtitles", StringId::SUBTITLES },
	{ "Test Screensaver", StringId::TEST_SCREENSAVER },
	{ "Purge Cache", StringId::PURGE_IMAGE_CACHE },
	{ "No episodes found for this season.", StringId::NO_RESULTS },
	{ "No streams returned for this selection.", StringId::NO_RESULTS },
	{ "No recommendations found.", StringId::NO_RESULTS },
	{ "No results found.", StringId::NO_RESULTS },
	{ "No items match this filter.", StringId::NO_RESULTS },
	{ "Loading streams from installed addons...", StringId::LOADING },
	{ "Loading catalog...", StringId::LOADING },
	{ "Searching catalog...", StringId::LOADING },
	{ "Searching addons...", StringId::LOADING },
	{ "Finding similar titles...", StringId::LOADING },
	{ "You Might Also Like", StringId::YOU_MIGHT_ALSO_ENJOY }
};

struct MultiLangPhrase {
	const char *t[LANG_COUNT];
};

// Comprehensive 28-language phrase dictionary for all extended UI strings, subtitles, modals, and genres
const MultiLangPhrase EXTRA_MULTI_PHRASES[] = {
	// Recommendations subtitle
	{{
		"Based on your watch history & viewer favorites",
		"Basado en tu historial y favoritos",
		"Basé sur votre historique et vos favoris",
		"Basierend auf deinem Verlauf & Favoriten",
		"Basato sulla cronologia e sui preferiti",
		"Baseado no seu histórico e favoritos",
		"Baseado no seu histórico e favoritos",
		"На основе вашей истории и избранного",
		"Na podstawie historii i ulubionych",
		"İzleme geçmişinize ve favorilere göre",
		"Gebaseerd op je kijkgeschiedenis en favorieten",
		"Baserat på din historik och favoriter",
		"Basert på seerhistorikk og favoritter",
		"Baseret på din historik og favoritter",
		"Perustuu katseluhistoriaan ja suosikkeihin",
		"Podle historie sledování a oblíbených",
		"A megtekintési előzmények alapján",
		"Pe baza istoricului și a preferințelor",
		"Βάσει ιστορικού και αγαπημένων",
		"視聴履歴と人気作品に基づくおすすめ",
		"시청 기록 및 인기 작품 기반 추천",
		"根据您的观看历史与热门收藏推荐",
		"根據您的觀看紀錄與熱門收藏推薦",
		"بناءً على سجل المشاهدة والمفضلة",
		"מבוסס על היסטוריית הצפייה שלך",
		"आपके देखने के इतिहास और पसंदीदा पर आधारित",
		"Berdasarkan riwayat tontonan & favorit",
		"Dựa trên lịch sử xem và mục yêu thích"
	}},
	// Cast hint
	{{
		"Click any actor or director to browse their filmography",
		"Pulsa en un actor o director para ver su filmografía",
		"Cliquez sur un acteur ou réalisateur pour voir ses films",
		"Klicke auf Schauspieler oder Regie für deren Filmografie",
		"Seleziona un attore o regista per vedere la filmografia",
		"Clique em qualquer ator ou diretor para ver a filmografia",
		"Selecione qualquer ator ou realizador para ver a filmografia",
		"Нажмите на актёра или режиссёра для просмотра фильмографии",
		"Wybierz aktora lub reżysera, aby zobaczyć filmografię",
		"Filmografisini görmek için bir oyuncuya veya yönetmene tıklayın",
		"Klik op een acteur of regisseur voor hun filmografie",
		"Klicka på en skådespelare eller regissör för filmografi",
		"Klikk på en skuespiller eller regissør for filmografi",
		"Klik på en skuespiller eller instruktør for filmografi",
		"Valitse näyttelijä tai ohjaaja nähdäksesi filmografian",
		"Kliknutím na herce či režiséra zobrazíte filmografii",
		"Kattints egy színészre vagy rendezőre a filmográfiához",
		"Apasă pe un actor sau regizor pentru filmografie",
		"Επιλέξτε ηθοποιό ή σκηνοθέτη για φιλμοגרαφία",
		"俳優や監督を選択すると出演作品一覧を表示します",
		"배우나 감독을 선택하면 출연 작품을 볼 수 있습니다",
		"点击任意演员或导演可浏览其参演作品集",
		"點擊任意演員或導演可瀏覽其作品集",
		"اضغط على أي ممثل أو مخرج لتصفح أعماله",
		"לחץ על שחקן או במאי לצפייה בפילמוגרפיה",
		"फ़िल्मोग्राफ़ी देखने के लिए किसी कलाकार या निर्देशक को चुनें",
		"Klik aktor atau sutradara untuk melihat filmografi",
		"Chọn diễn viên hoặc đạo diễn để xem danh sách phim"
	}},
	// Cast & Crew organized subtitle
	{{
		"Organized by role with photos \xC2\xB7 Press \xE2\x95\xB3 on any person to view filmography",
		"Organizado por rol con fotos \xC2\xB7 Pulsa \xE2\x95\xB3 para ver filmografía",
		"Organisé par rôle avec photos \xC2\xB7 Appuyez sur \xE2\x95\xB3 pour la filmographie",
		"Nach Rolle mit Fotos sortiert \xC2\xB7 \xE2\x95\xB3 für Filmografie drücken",
		"Organizzato per ruolo con foto \xC2\xB7 Premi \xE2\x95\xB3 per la filmografia",
		"Organizado por função com fotos \xC2\xB7 Pressione \xE2\x95\xB3 para ver filmografia",
		"Organizado por função com fotos \xC2\xB7 Prima \xE2\x95\xB3 para ver filmografia",
		"По ролям с фото \xC2\xB7 Нажмите \xE2\x95\xB3 для просмотра фильмографии",
		"Według ról ze zdjęciami \xC2\xB7 Naciśnij \xE2\x95\xB3, aby zobaczyć filmografię",
		"Fotoğraflarla role göre \xC2\xB7 Filmografi için \xE2\x95\xB3 tuşuna basın",
		"Per rol met foto's \xC2\xB7 Druk op \xE2\x95\xB3 voor filmografie",
		"Sorterat efter roll med foton \xC2\xB7 Tryck \xE2\x95\xB3 för filmografi",
		"Sortert etter rolle med bilder \xC2\xB7 Trykk \xE2\x95\xB3 for filmografi",
		"Sorteret efter rolle med fotos \xC2\xB7 Tryk \xE2\x95\xB3 for filmografi",
		"Järjestetty rooleittain kuvilla \xC2\xB7 Paina \xE2\x95\xB3 nähdäksesi filmografian",
		"Seřazeno podle rolí s fotkami \xC2\xB7 Stiskněte \xE2\x95\xB3 pro filmografii",
		"Szerepek szerint fotókkal \xC2\xB7 Nyomj \xE2\x95\xB3 gombot a filmográfiához",
		"Organizat pe roluri cu poze \xC2\xB7 Apasă \xE2\x95\xB3 pentru filmografie",
		"Ανά ρόλο με φωτογραφίες \xC2\xB7 Πατήστε \xE2\x95\xB3 για φιλμογραφία",
		"役職・写真付き一覧 \xC2\xB7 \xE2\x95\xB3 で出演作品を表示",
		"역할별 사진 목록 \xC2\xB7 \xE2\x95\xB3 버튼으로 필모그래피 보기",
		"按职务分类附照片 \xC2\xB7 按 \xE2\x95\xB3 查看个人作品集",
		"按職務分類附照片 \xC2\xB7 按 \xE2\x95\xB3 查看個人作品集",
		"مرتب حسب الدور مع الصور \xC2\xB7 اضغط \xE2\x95\xB3 لعرض الأعمال",
		"מסודר לפי תפקיד עם תמונות \xC2\xB7 לחץ \xE2\x95\xB3 לפילמוגרפיה",
		"फ़ोटो के साथ भूमिका अनुसार \xC2\xB7 फ़िल्मोग्राफ़ी के लिए \xE2\x95\xB3 दबाएँ",
		"Diurutkan per peran dengan foto \xC2\xB7 Tekan \xE2\x95\xB3 untuk filmografi",
		"Sắp xếp theo vai trò kèm ảnh \xC2\xB7 Nhấn \xE2\x95\xB3 để xem danh sách phim"
	}},
	// Settings main subtitle
	{{
		"Select a category to configure Stremio PS4",
		"Selecciona una categoría para configurar Stremio PS4",
		"Sélectionnez une catégorie pour configurer Stremio PS4",
		"Wähle eine Kategorie zum Konfigurieren von Stremio PS4",
		"Seleziona una categoria per configurare Stremio PS4",
		"Selecione uma categoria para configurar o Stremio PS4",
		"Selecione uma categoria para configurar o Stremio PS4",
		"Выберите категорию для настройки Stremio PS4",
		"Wybierz kategorię, aby skonfigurować Stremio PS4",
		"Stremio PS4'ü yapılandırmak için bir kategori seçin",
		"Selecteer een categorie om Stremio PS4 in te stellen",
		"Välj en kategori för att konfigurera Stremio PS4",
		"Velg en kategori for å konfigurere Stremio PS4",
		"Vælg en kategori for at konfigurere Stremio PS4",
		"Valitse kategoria määrittääksesi Stremio PS4:n",
		"Vyberte kategorii pro nastavení Stremio PS4",
		"Válassz kategóriát a Stremio PS4 beállításához",
		"Selectează o categorie pentru a configura Stremio PS4",
		"Επιλέξτε κατηγορία για ρύθμιση του Stremio PS4",
		"カテゴリーを選択して Stremio PS4 を設定します",
		"카테고리를 선택하여 Stremio PS4를 설정하세요",
		"选择一个分类以配置 Stremio PS4",
		"選擇一個分類以設定 Stremio PS4",
		"اختر فئة لضبط إعدادات Stremio PS4",
		"בחר קטגוריה להגדרת Stremio PS4",
		"Stremio PS4 कॉन्फ़िगर करने के लिए एक श्रेणी चुनें",
		"Pilih kategori untuk mengatur Stremio PS4",
		"Chọn một danh mục để cấu hình Stremio PS4"
	}},
	// See More Info
	{{
		"See More Info", "Más información", "Plus d'infos", "Mehr Infos", "Più informazioni",
		"Mais informações", "Mais informações", "Подробнее", "Więcej informacji", "Daha Fazla Bilgi",
		"Meer informatie", "Mer info", "Mer info", "Mere info", "Lisätietoja",
		"Více informací", "További információ", "Mai multe informații", "Περισσότερες πληροφορίες", "詳細情報",
		"상세 정보", "更多详情", "更多詳情", "مزيد من المعلومات", "מידע נוסף",
		"अधिक जानकारी", "Info Selengkapnya", "Thêm thông tin"
	}},
	// Directors
	{{
		"Directors", "Directores", "Réalisateurs", "Regie", "Registi",
		"Diretores", "Realizadores", "Режиссёры", "Reżyserzy", "Yönetmenler",
		"Regisseurs", "Regissörer", "Regissører", "Instruktører", "Ohjaajat",
		"Režiséři", "Rendezők", "Regizori", "Σκηνοθέτες", "監督",
		"감독", "导演", "導演", "المخرجون", "במאים",
		"निर्देशक", "Sutradara", "Đạo diễn"
	}},
	// Producers
	{{
		"Producers", "Productores", "Producteurs", "Produzenten", "Produttori",
		"Produtores", "Produtores", "Продюсеры", "Producenci", "Yapımcılar",
		"Producenten", "Producenter", "Produsenter", "Producere", "Tuottajat",
		"Producenti", "Producerek", "Producători", "Παραγωγοί", "プロデューサー",
		"프로듀서", "制片人", "製片人", "المنتجون", "מפיקים",
		"निर्माता", "Produser", "Nhà sản xuất"
	}},
	// Producer
	{{
		"Producer", "Productor", "Producteur", "Produzent", "Produttore",
		"Produtor", "Produtor", "Продюсер", "Producent", "Yapımcı",
		"Producent", "Producent", "Produsent", "Producer", "Tuottaja",
		"Producent", "Producer", "Producător", "Παραγωγός", "プロデューサー",
		"프로듀서", "制片人", "製片人", "منتج", "מפיק",
		"निर्माता", "Produser", "Nhà sản xuất"
	}},
	// Writers
	{{
		"Writers", "Guionistas", "Scénaristes", "Drehbuch", "Sceneggiatori",
		"Roteiristas", "Argumentistas", "Сценаристы", "Scenarzyści", "Senaristler",
		"Scenaristen", "Manusförfattare", "Manusforfattere", "Manuskriptforfattere", "Käsikirjoittajat",
		"Scenáristé", "Forgatókönyvírók", "Scenariști", "Σεναριογράφοι", "脚本",
		"각본", "编剧", "編劇", "الكتّاب", "תסריטאים",
		"लेखक", "Penulis", "Biên kịch"
	}},
	// Writer
	{{
		"Writer", "Guionista", "Scénariste", "Drehbuchautor", "Sceneggiatore",
		"Roteirista", "Argumentista", "Сценарист", "Scenarzysta", "Senarist",
		"Scenarist", "Manusförfattare", "Manusforfatter", "Manuskriptforfatter", "Käsikirjoittaja",
		"Scenárista", "Forgatókönyvíró", "Scenarist", "Σεναριογράφος", "脚本",
		"각본가", "编剧", "編劇", "كاتب", "תסריטאי",
		"लेखक", "Penulis", "Biên kịch"
	}},
	// Main Cast (Top 10)
	{{
		"Main Cast (Top 10)", "Reparto principal (Top 10)", "Distribution principale (Top 10)", "Hauptbesetzung (Top 10)", "Cast principale (Top 10)",
		"Elenco principal (Top 10)", "Elenco principal (Top 10)", "В главных ролях (Топ 10)", "Główna obsada (Top 10)", "Başroller (İlk 10)",
		"Hoofdcast (Top 10)", "Huvudrollsinnehavare (Topp 10)", "Hovedrolleinnehavere (Topp 10)", "Hovedroller (Top 10)", "Pääosissa (Top 10)",
		"Hlavní obsazení (Top 10)", "Főszereplők (Top 10)", "Distribuția principală (Top 10)", "Κύριο Καστ (Top 10)", "主要キャスト (トップ10)",
		"주요 출연진 (Top 10)", "主要演员 (前10名)", "主要演員 (前10名)", "طاقم التمثيل الرئيسي (أفضل 10)", "צוות שחקנים ראשי (טופ 10)",
		"मुख्य कलाकार (शीर्ष 10)", "Pemeran Utama (Top 10)", "Diễn viên chính (Top 10)"
	}},
	// Full Synopsis
	{{
		"Full Synopsis", "Sinopsis completa", "Synopsis complet", "Vollständige Handlung", "Sinossi completa",
		"Sinopse completa", "Sinopse completa", "Полное описание", "Pełny opis fabuły", "Tam Özet",
		"Volledige synopsis", "Fullständig handling", "Fullstendig handling", "Fuldt resumé", "Täydellinen juonikuvaus",
		"Úplný děj", "Teljes szinopszis", "Sinopsis complet", "Πλήρης σύνοψη", "あらすじ全文",
		"전체 줄거리", "完整剧情简介", "完整劇情簡介", "الملخص الكامل", "תקציר מלא",
		"पूरा सारांश", "Sinopsis Lengkap", "Tóm tắt đầy đủ"
	}},
	// Release & Classification
	{{
		"Release & Classification", "Estreno y clasificación", "Sortie et classification", "Veröffentlichung & Einstufung", "Uscita e classificazione",
		"Lançamento e classificação", "Lançamento e classificação", "Выпуск и классификация", "Premiera i klasyfikacja", "Yayın ve Sınıflandırma",
		"Release en classificatie", "Utgivning & klassificering", "Utgivelse og klassifisering", "Udgivelse & klassificering", "Julkaisu ja luokitus",
		"Vydání a klasifikace", "Megjelenés és besorolás", "Lansare și clasificare", "Κυκλοφορία & Ταξινόμηση", "公開・区分情報",
		"개봉 및 등급 정보", "发行与分级信息", "發行與分級資訊", "الإصدار والتصنيف", "יציאה וסיווג",
		"रिलीज़ और वर्गीकरण", "Rilis & Klasifikasi", "Phát hành & Phân loại"
	}},
	// Reception & Box Office
	{{
		"Reception & Box Office", "Recepción y premios", "Réception et récompenses", "Rezeption & Auszeichnungen", "Accoglienza e premi",
		"Recepção e prémios", "Recepção e prémios", "Оценки и награды", "Odbiór i nagrody", "Değerlendirme ve Ödüller",
		"Ontvangst & prijzen", "Mottagande & utmärkelser", "Mottakelse og priser", "Modtagelse & priser", "Vastaanotto ja palkinnot",
		"Hodnocení a ocenění", "Fogadtatás és díjak", "Recepție și premii", "Υποδοχή & Βραβεία", "評価・受賞歴",
		"평가 및 수상 내역", "口碑与奖项", "口碑與獎項", "التقييمات والجوائز", "ביקורות ופרסים",
		"रेटिंग और पुरस्कार", "Ulasan & Penghargaan", "Đánh giá & Giải thưởng"
	}},
	// Genres & Origin
	{{
		"Genres & Origin", "Géneros y origen", "Genres et origine", "Genres & Herkunft", "Generi e origine",
		"Gêneros e origem", "Géneros e origem", "Жанры и страна", "Gatunki i pochodzenie", "Türler ve Ülke",
		"Genres & herkomst", "Genrer & ursprung", "Sjangere og opprinnelse", "Genrer & oprindelse", "Genret ja alkuperä",
		"Žánry a původ", "Műfajok és származás", "Genuri și origine", "Είδη & Προέλευση", "ジャンル・製作国",
		"장르 및 제작 국가", "类型与制片地区", "類型與製片地區", "الأنواع والبلد", "ז'אנרים ומדינה",
		"शैली और देश", "Genre & Negara Asal", "Thể loại & Quốc gia"
	}},
	// Key Credits Overview
	{{
		"Key Credits Overview", "Créditos principales", "Crédits principaux", "Wichtige Mitwirkende", "Crediti principali",
		"Créditos principais", "Créditos principais", "Основные создатели", "Główni twórcy", "Ana Kadro Özeti",
		"Belangrijkste credits", "Viktiga medverkande", "Viktige bidragsytere", "Vigtigste medvirkende", "Keskeiset tekijät",
		"Hlavní tvůrci", "Főbb alkotók", "Credite principale", "Κύριοι Συντελεστές", "主要スタッフ概要",
		"주요 제작진 개요", "核心主创概览", "核心主創概覽", "نظرة عامة على صناع العمل", "סקירת יוצרים מרכזיים",
		"प्रमुख क्रू विवरण", "Ringkasan Kru Utama", "Tổng quan đoàn làm phim"
	}},
	// Episodes
	{{
		"Episodes", "Episodios", "Épisodes", "Folgen", "Episodi",
		"Episódios", "Episódios", "Серии", "Odcinki", "Bölümler",
		"Afleveringen", "Avsnitt", "Episoder", "Afsnit", "Jaksot",
		"Epizody", "Epizódok", "Episoade", "Επεισόδια", "エピソード",
		"에피소드", "剧集列表", "劇集列表", "الحلقات", "פרקים",
		"एपिसोड", "Episode", "Tập phim"
	}},
	// Play Trailer
	{{
		"\xE2\x96\xB6 Play Trailer", "\xE2\x96\xB6 Ver tráiler", "\xE2\x96\xB6 Bande-annonce", "\xE2\x96\xB6 Trailer abspielen", "\xE2\x96\xB6 Guarda trailer",
		"\xE2\x96\xB6 Ver trailer", "\xE2\x96\xB6 Ver trailer", "\xE2\x96\xB6 Трейлер", "\xE2\x96\xB6 Zwiastun", "\xE2\x96\xB6 Fragmanı Oynat",
		"\xE2\x96\xB6 Trailer afspelen", "\xE2\x96\xB6 Spela trailer", "\xE2\x96\xB6 Spill trailer", "\xE2\x96\xB6 Afspil trailer", "\xE2\x96\xB6 Katso traileri",
		"\xE2\x96\xB6 Přehrát trailer", "\xE2\x96\xB6 Előzetes", "\xE2\x96\xB6 Redă trailer", "\xE2\x96\xB6 Αναπαραγωγή τρέιλερ", "\xE2\x96\xB6 予告編を再生",
		"\xE2\x96\xB6 예고편 재생", "\xE2\x96\xB6 播放预告片", "\xE2\x96\xB6 播放預告片", "\xE2\x96\xB6 تشغيل الإعلان", "\xE2\x96\xB6 נגן טריילר",
		"\xE2\x96\xB6 ट्रेलर चलाएँ", "\xE2\x96\xB6 Putar Trailer", "\xE2\x96\xB6 Phát Trailer"
	}},
	// Settings Main Row Subtitles
	{{
		"Choose from 28 languages \xC2\xB7 Press \xE2\x95\xB3 or \xE2\x97\x80/\xE2\x96\xB6",
		"Elige entre 28 idiomas \xC2\xB7 Pulsa \xE2\x95\xB3 o \xE2\x97\x80/\xE2\x96\xB6",
		"Choisissez parmi 28 langues \xC2\xB7 Appuyez sur \xE2\x95\xB3 ou \xE2\x97\x80/\xE2\x96\xB6",
		"Aus 28 Sprachen wählen \xC2\xB7 \xE2\x95\xB3 oder \xE2\x97\x80/\xE2\x96\xB6 drücken",
		"Scegli tra 28 lingue \xC2\xB7 Premi \xE2\x95\xB3 o \xE2\x97\x80/\xE2\x96\xB6",
		"Escolha entre 28 idiomas \xC2\xB7 Pressione \xE2\x95\xB3 ou \xE2\x97\x80/\xE2\x96\xB6",
		"Escolha entre 28 idiomas \xC2\xB7 Prima \xE2\x95\xB3 ou \xE2\x97\x80/\xE2\x96\xB6",
		"Выберите из 28 языков \xC2\xB7 Нажмите \xE2\x95\xB3 или \xE2\x97\x80/\xE2\x96\xB6",
		"Wybierz z 28 języków \xC2\xB7 Naciśnij \xE2\x95\xB3 lub \xE2\x97\x80/\xE2\x96\xB6",
		"28 dil arasından seçin \xC2\xB7 \xE2\x95\xB3 veya \xE2\x97\x80/\xE2\x96\xB6 tuşuna basın",
		"Kies uit 28 talen \xC2\xB7 Druk op \xE2\x95\xB3 of \xE2\x97\x80/\xE2\x96\xB6",
		"Välj bland 28 språk \xC2\xB7 Tryck \xE2\x95\xB3 eller \xE2\x97\x80/\xE2\x96\xB6",
		"Velg blant 28 språk \xC2\xB7 Trykk \xE2\x95\xB3 eller \xE2\x97\x80/\xE2\x96\xB6",
		"Vælg mellem 28 sprog \xC2\xB7 Tryk \xE2\x95\xB3 eller \xE2\x97\x80/\xE2\x96\xB6",
		"Valitse 28 kielestä \xC2\xB7 Paina \xE2\x95\xB3 tai \xE2\x97\x80/\xE2\x96\xB6",
		"Vyberte z 28 jazyků \xC2\xB7 Stiskněte \xE2\x95\xB3 nebo \xE2\x97\x80/\xE2\x96\xB6",
		"Válassz 28 nyelv közül \xC2\xB7 Nyomj \xE2\x95\xB3 vagy \xE2\x97\x80/\xE2\x96\xB6 gombot",
		"Alege din 28 de limbi \xC2\xB7 Apasă \xE2\x95\xB3 sau \xE2\x97\x80/\xE2\x96\xB6",
		"Επιλέξτε από 28 γλώσσες \xC2\xB7 Πατήστε \xE2\x95\xB3 ή \xE2\x97\x80/\xE2\x96\xB6",
		"28言語から選択 \xC2\xB7 \xE2\x95\xB3 または \xE2\x97\x80/\xE2\x96\xB6 を押す",
		"28개 언어 중 선택 \xC2\xB7 \xE2\x95\xB3 또는 \xE2\x97\x80/\xE2\x96\xB6 누르기",
		"支持28种语言 \xC2\xB7 按 \xE2\x95\xB3 或 \xE2\x97\x80/\xE2\x96\xB6 切换",
		"支援28種語言 \xC2\xB7 按 \xE2\x95\xB3 或 \xE2\x97\x80/\xE2\x96\xB6 切換",
		"اختر من بين 28 لغة \xC2\xB7 اضغط \xE2\x95\xB3 أو \xE2\x97\x80/\xE2\x96\xB6",
		"בחר מתוך 28 שפות \xC2\xB7 לחץ \xE2\x95\xB3 או \xE2\x97\x80/\xE2\x96\xB6",
		"28 भाषाओं में से चुनें \xC2\xB7 \xE2\x95\xB3 या \xE2\x97\x80/\xE2\x96\xB6 दबाएँ",
		"Pilih dari 28 bahasa \xC2\xB7 Tekan \xE2\x95\xB3 atau \xE2\x97\x80/\xE2\x96\xB6",
		"Chọn từ 28 ngôn ngữ \xC2\xB7 Nhấn \xE2\x95\xB3 hoặc \xE2\x97\x80/\xE2\x96\xB6"
	}},
	{{
		"Profile, active email, and sign out",
		"Perfil, correo activo y cerrar sesión",
		"Profil, e-mail actif et déconnexion",
		"Profil, aktive E-Mail und Abmelden",
		"Profilo, email attiva e disconnessione",
		"Perfil, e-mail ativo e encerrar sessão",
		"Perfil, e-mail ativo e terminar sessão",
		"Профиль, активный email и выход",
		"Profil, aktywny e-mail i wylogowanie",
		"Profil, aktif e-posta ve çıkış",
		"Profiel, actief e-mailadres en uitloggen",
		"Profil, aktiv e-post och logga ut",
		"Profil, aktiv e-post og logg ut",
		"Profil, aktiv e-mail og log ud",
		"Profiili, sähköposti ja uloskirjautuminen",
		"Profil, aktivní e-mail a odhlášení",
		"Profil, aktív e-mail és kijelentkezés",
		"Profil, email activ și deconectare",
		"Προφίλ, ενεργό email και αποσύνδεση",
		"プロフィール、メールアドレス、ログアウト",
		"프로필, 활성 이메일 및 로그아웃",
		"个人资料、当前邮箱与退出登录",
		"個人資料、目前信箱與登出",
		"الملف الشخصي والبريد الإلكتروني وتسجيل الخروج",
		"פרופיל, אימייל פעיל והתנתקות",
		"प्रोफ़ाइल, सक्रिय ईमेल और साइन आउट",
		"Profil, email aktif, dan keluar",
		"Hồ sơ, email đang dùng và đăng xuất"
	}},
	{{
		"UI scale, home scale, theme, custom colors, text color",
		"Escala de interfaz, inicio, tema y colores personalizados",
		"Échelle UI, accueil, thème, couleurs personnalisées et texte",
		"UI-Skalierung, Startseite, Design, eigene Farben & Textfarbe",
		"Scala UI, home, tema, colori personalizzati e colore testo",
		"Escala da UI, início, tema, cores personalizadas e texto",
		"Escala da UI, início, tema, cores personalizadas e texto",
		"Масштаб интерфейса, темы, свои цвета и цвет текста",
		"Skala UI, ekran główny, motyw, własne kolory i kolor tekstu",
		"Arayüz ölçeği, ana ekran, tema, özel renkler ve metin rengi",
		"UI-schaal, startscherm, thema, aangepaste kleuren en tekst",
		"UI-skala, hemskärm, tema, egna färger och textfärg",
		"UI-skala, hjemskjerm, tema, egne farger og tekstfarge",
		"UI-skala, startskærm, tema, egne farver og tekstfarve",
		"Käyttöliittymän skaalaus, teema, omat värit ja tekstin väri",
		"Měřítko UI, domovská obrazovka, motiv, vlastní barvy a text",
		"UI méretezés, kezdőlap, téma, egyéni színek és szövegszín",
		"Scalare UI, ecran principal, temă, culori personalizate și text",
		"Κλίμακα UI, αρχική, θέμα, προσαρμοσμένα χρώματα & κείμενο",
		"UI倍率、ホーム倍率、テーマ、カスタム配色、文字色",
		"UI 배율, 홈 배율, 테마, 사용자 색상 및 텍스트 색상",
		"界面缩放、首页缩放、主题、自定义配色与文字颜色",
		"介面縮放、首頁縮放、主題、自訂配色與文字顏色",
		"حجم الواجهة، الشاشة الرئيسية، السمة، الألوان المخصصة ولون النص",
		"קנה מידה, מסך בית, ערכת נושא, צבעים מותאמים וצבע טקסט",
		"UI स्केल, होम स्केल, थीम, कस्टम रंग और टेक्स्ट रंग",
		"Skala UI, beranda, tema, warna kustom, warna teks",
		"Tỷ lệ UI, trang chủ, giao diện, màu tùy chỉnh, màu chữ"
	}},
	{{
		"Default quality, resume, autoplay, subtitle style & delay",
		"Calidad por defecto, reanudar, reproducción automática y subtítulos",
		"Qualité par défaut, reprise, lecture auto, style et délai des sous-titres",
		"Standardqualität, Fortsetzen, Autoplay, Untertitelstil & Verzögerung",
		"Qualità predefinita, ripresa, autoplay, stile e ritardo sottotitoli",
		"Qualidade padrão, retomar, reprodução automática e legendas",
		"Qualidade padrão, retomar, reprodução automática e legendas",
		"Качество по умолчанию, продолжение, автовоспроизведение и субтитры",
		"Domyślna jakość, wznawianie, autoodtwarzanie, styl i opóźnienie napisów",
		"Varsayılan kalite, devam etme, otomatik oynatma ve altyazı ayarları",
		"Standaardkwaliteit, hervatten, autoplay, ondertitelstijl en vertraging",
		"Standardkvalitet, återuppta, autoplay, undertextstil och fördröjning",
		"Standardkvalitet, fortsett, autospill, undertekststil og forsinkelse",
		"Standardkvalitet, genoptag, autoplay, undertekststil og forsinkelse",
		"Oletuslaatu, jatkaminen, automaattitoisto ja tekstitysten asetukset",
		"Výchozí kvalita, pokračování, automatické přehrávání a titulky",
		"Alapértelmezett minőség, folytatás, automatikus lejátszás és feliratok",
		"Calitate implicită, reluare, redare automată, stil și decalaj subtitrări",
		"Προεπιλεγμένη ποιότητα, συνέχιση, αυτόματη αναπαραγωγή & υπότιτλοι",
		"標準画質、レジューム再生、自動再生、字幕スタイルと遅延調整",
		"기본 화질, 이어보기, 자동 재생, 자막 스타일 및 싱크 조절",
		"默认画质、断点续播、自动连播、字幕样式与时间轴延迟",
		"預設畫質、斷點續播、自動連播、字幕樣式與時間軸延遲",
		"الجودة الافتراضية، الاستئناف، التشغيل التلقائي، نمط وتأخير الترجمة",
		"איכות ברירת מחדל, המשך צפייה, ניגון אוטומטי, סגנון והשהיית כתוביות",
		"डिफ़ॉल्ट गुणवत्ता, रीज़्यूम, ऑटोप्ले, सबटाइटल शैली और देरी",
		"Kualitas default, lanjutkan, putar otomatis, gaya & jeda subtitle",
		"Chất lượng mặc định, phát tiếp, tự động phát, kiểu & độ trễ phụ đề"
	}},
	{{
		"Idle timeout, still watching prompt, cosmic screensaver",
		"Tiempo de inactividad, aviso «¿Sigues viendo?» y protector espacial",
		"Délai d'inactivité, invite « Toujours là ? » et économiseur cosmique",
		"Inaktivitätszeit, „Schaust du noch?“-Abfrage, kosmischer Bildschirmschoner",
		"Timeout inattività, avviso «Stai ancora guardando?» e salvaschermo",
		"Tempo ocioso, aviso «Ainda assistindo?» e protetor de tela espacial",
		"Tempo inativo, aviso «Ainda a ver?» e proteção de ecrã espacial",
		"Таймаут ожидания, проверка просмотра и космическая заставка",
		"Czas bezczynności, pytanie „Nadal oglądasz?” i wygaszacz ekranu",
		"Boşta kalma süresi, izlemeye devam istemi ve uzay ekran koruyucu",
		"Time-out bij inactiviteit, 'Kijk je nog?'-melding en screensaver",
		"Inaktivitetstid, 'Tittar du fortfarande?'-fråga och skärmsläckare",
		"Inaktivitetstid, 'Ser du fortsatt?'-spørsmål og skjermsparer",
		"Inaktivitetstid, 'Ser du stadig med?'-besked og pauseskærm",
		"Valmiusaika, 'Katsotko vielä?' -kysely ja näytönsäästäjä",
		"Čas nečinnosti, dotaz „Stále sledujete?“ a spořič obrazovky",
		"Tétlenségi idő, „Még mindig nézed?” kérdés és képernyőkímélő",
		"Timp inactivitate, mesaj „Mai vizionezi?” și screensaver cosmic",
		"Χρόνος αδράνειας, ερώτηση «Βλέπετε ακόμα;» και προφύλαξη οθόνης",
		"待機時間、「まだ視聴中ですか？」確認、宇宙・映画スクリーンセーバー",
		"절전 대기 시간, 시청 확인 알림 및 우주/시네마 화면 보호기",
		"待机超时、“仍在观看？”提示与深空/电影屏保",
		"待機逾時、「仍在觀看？」提示與深空/電影螢幕保護程式",
		"مهلة الخمول، تنبيه «هل ما زلت تشاهد؟» وشاشة التوقف الكونية",
		"זמן המתנה, התראת 'עדיין צופה?' ושומר מסך",
		"निष्क्रिय समय, 'अभी भी देख रहे हैं?' प्रॉम्प्ट और स्क्रीनसेवर",
		"Batas waktu diam, tanya 'Masih Menonton?', dan screensaver",
		"Thời gian chờ, nhắc 'Bạn vẫn đang xem?' và trình bảo vệ màn hình"
	}},
	{{
		"Disk cache management, app build, and runtime info",
		"Gestión de caché en disco, versión de la app e información del sistema",
		"Gestion du cache disque, version de l'application et infos système",
		"Festplatten-Cache, App-Version und Laufzeitinformationen",
		"Gestione cache su disco, versione app e informazioni di sistema",
		"Gerenciamento de cache em disco, versão do app e informações",
		"Gestão de cache em disco, versão da aplicação e informações",
		"Управление кэшем диска, сборка приложения и сведения о системе",
		"Zarządzanie pamięcią podręczną, wersja aplikacji i informacje",
		"Disk önbellek yönetimi, uygulama sürümü ve çalışma bilgileri",
		"Schijfcachebeheer, app-versie en systeeminformatie",
		"Diskcachehantering, appversion och systeminformation",
		"Diskbufferhåndtering, appversjon og systeminformasjon",
		"Diskcachestyring, appversion og systeminformation",
		"Levyvälimuistin hallinta, sovellusversio ja järjestelmätiedot",
		"Správa mezipaměti disku, verze aplikace a systémové informace",
		"Lemez gyorsítótár kezelése, alkalmazás verzió és rendszerinfó",
		"Gestionare cache disc, versiune aplicație și informații sistem",
		"Διαχείριση προσωρινής μνήμης, έκδοση εφαρμογής και σύστημα",
		"ディスクキャッシュ管理、アプリビルド、ランタイム情報",
		"디스크 캐시 관리, 앱 빌드 및 런타임 시스템 정보",
		"磁盘缓存清理、应用版本与硬件解码运行信息",
		"磁碟快取清理、應用程式版本與硬體解碼執行資訊",
		"إدارة ذاكرة التخزين المؤقت وإصدار التطبيق ومعلومات النظام",
		"ניהול מטמון דיסק, גרסת אפליקציה ומידע מערכת",
		"डिस्क कैश प्रबंधन, ऐप बिल्ड और सिस्टम जानकारी",
		"Manajemen cache disk, versi aplikasi, dan info sistem",
		"Quản lý bộ nhớ đệm, phiên bản ứng dụng và thông tin hệ thống"
	}},
	// Submenu subtitles & values
	{{
		"Use \xE2\x96\xB2/\xE2\x96\xBC to browse languages and press \xE2\x95\xB3 to apply, or use \xE2\x97\x80/\xE2\x96\xB6 on row 1",
		"Usa \xE2\x96\xB2/\xE2\x96\xBC para explorar idiomas y pulsa \xE2\x95\xB3 para aplicar, o usa \xE2\x97\x80/\xE2\x96\xB6",
		"Utilisez \xE2\x96\xB2/\xE2\x96\xBC pour parcourir les langues et \xE2\x95\xB3 pour appliquer, ou \xE2\x97\x80/\xE2\x96\xB6",
		"Mit \xE2\x96\xB2/\xE2\x96\xBC Sprachen durchsuchen und \xE2\x95\xB3 zum Anwenden drücken, oder \xE2\x97\x80/\xE2\x96\xB6",
		"Usa \xE2\x96\xB2/\xE2\x96\xBC per sfogliare le lingue e premi \xE2\x95\xB3 per applicare, o usa \xE2\x97\x80/\xE2\x96\xB6",
		"Use \xE2\x96\xB2/\xE2\x96\xBC para navegar pelos idiomas e pressione \xE2\x95\xB3 para aplicar",
		"Use \xE2\x96\xB2/\xE2\x96\xBC para navegar pelos idiomas e prima \xE2\x95\xB3 para aplicar",
		"Используйте \xE2\x96\xB2/\xE2\x96\xBC для выбора языка и нажмите \xE2\x95\xB3 для применения",
		"Użyj \xE2\x96\xB2/\xE2\x96\xBC, aby przeglądać języki i naciśnij \xE2\x95\xB3, aby zastosować",
		"Dilleri gezmek için \xE2\x96\xB2/\xE2\x96\xBC kullanın ve uygulamak için \xE2\x95\xB3 tuşuna basın",
		"Gebruik \xE2\x96\xB2/\xE2\x96\xBC om talen te kiezen en druk op \xE2\x95\xB3 om toe te passen",
		"Använd \xE2\x96\xB2/\xE2\x96\xBC för att bläddra bland språk och tryck \xE2\x95\xB3 för att välja",
		"Bruk \xE2\x96\xB2/\xE2\x96\xBC for å bla gjennom språk og trykk \xE2\x95\xB3 for å bruke",
		"Brug \xE2\x96\xB2/\xE2\x96\xBC til at gennemse sprog og tryk \xE2\x95\xB3 for at anvende",
		"Selaa kieliä \xE2\x96\xB2/\xE2\x96\xBC-painikkeilla ja ota käyttöön painamalla \xE2\x95\xB3",
		"Pomocí \xE2\x96\xB2/\xE2\x96\xBC procházejte jazyky a stisknutím \xE2\x95\xB3 je použijte",
		"Használd a \xE2\x96\xB2/\xE2\x96\xBC gombokat a nyelvekhez, és nyomj \xE2\x95\xB3 gombot",
		"Folosește \xE2\x96\xB2/\xE2\x96\xBC pentru a răsfoi limbile și apasă \xE2\x95\xB3 pentru a aplica",
		"Χρησιμοποιήστε \xE2\x96\xB2/\xE2\x96\xBC για επιλογή γλώσσας και πατήστε \xE2\x95\xB3",
		"\xE2\x96\xB2/\xE2\x96\xBC で言語を選択し \xE2\x95\xB3 で適用、または1行目で \xE2\x97\x80/\xE2\x96\xB6 を使用",
		"\xE2\x96\xB2/\xE2\x96\xBC로 언어를 탐색하고 \xE2\x95\xB3를 눌러 적용하거나 \xE2\x97\x80/\xE2\x96\xB6 사용",
		"使用 \xE2\x96\xB2/\xE2\x96\xBC 浏览语言并按 \xE2\x95\xB3 应用，或在第一行按 \xE2\x97\x80/\xE2\x96\xB6",
		"使用 \xE2\x96\xB2/\xE2\x96\xBC 瀏覽語言並按 \xE2\x95\xB3 套用，或在第一行按 \xE2\x97\x80/\xE2\x96\xB6",
		"استخدم \xE2\x96\xB2/\xE2\x96\xBC لتصفح اللغات واضغط \xE2\x95\xB3 للتطبيق",
		"השתמש ב-\xE2\x96\xB2/\xE2\x96\xBC לבחירת שפה ולחץ \xE2\x95\xB3 להחלה",
		"भाषाएँ देखने के लिए \xE2\x96\xB2/\xE2\x96\xBC का उपयोग करें और लागू करने के लिए \xE2\x95\xB3 दबाएँ",
		"Gunakan \xE2\x96\xB2/\xE2\x96\xBC untuk memilih bahasa dan tekan \xE2\x95\xB3 untuk menerapkan",
		"Dùng \xE2\x96\xB2/\xE2\x96\xBC để duyệt ngôn ngữ và nhấn \xE2\x95\xB3 để áp dụng"
	}},
	{{
		"Applies translations across menus, buttons, and settings",
		"Aplica traducciones en todos los menús, botones y ajustes",
		"Applique les traductions aux menus, boutons et paramètres",
		"Wendet Übersetzungen auf Menüs, Schaltflächen und Einstellungen an",
		"Applica le traduzioni a menu, pulsanti e impostazioni",
		"Aplica traduções em menus, botões e configurações",
		"Aplica traduções nos menus, botões e definições",
		"Применяет перевод ко всем меню, кнопкам и настройкам",
		"Stosuje tłumaczenia w menu, przyciskach i ustawieniach",
		"Çevirileri menülere, düğmelere ve ayarlara uygular",
		"Past vertalingen toe op menu's, knoppen en instellingen",
		"Tillämpar översättningar på menyer, knappar och inställningar",
		"Bruker oversettelser på menyer, knapper og innstillinger",
		"Anvender oversættelser på menuer, knapper og indstillinger",
		"Ottaa käännökset käyttöön valikoissa, painikkeissa ja asetuksissa",
		"Použije překlady v nabídkách, tlačítkách a nastaveních",
		"Alkalmazza a fordításokat a menükben, gombokon és beállításokban",
		"Aplică traducerile în meniuri, butoane și setări",
		"Εφαρμόζει μεταφράσεις σε μενού, κουμπιά και ρυθμίσεις",
		"メニュー、ボタン、設定画面のすべてに翻訳を適用します",
		"메뉴, 버튼 및 설정 전반에 번역을 적용합니다",
		"将所选语言翻译应用于所有菜单、按钮和设置",
		"將所選語言翻譯套用於所有選單、按鈕和設定",
		"يطبق الترجمة على جميع القوائم والأزرار والإعدادات",
		"מחיל תרגומים בכל התפריטים, הכפתורים וההגדרות",
		"मेनू, बटन और सेटिंग्स में अनुवाद लागू करता है",
		"Menerapkan terjemahan pada menu, tombol, dan pengaturan",
		"Áp dụng bản dịch cho tất cả menu, nút bấm và cài đặt"
	}},
	{{
		"Selected \xE2\x9C\x93", "Seleccionado \xE2\x9C\x93", "Sélectionné \xE2\x9C\x93", "Ausgewählt \xE2\x9C\x93", "Selezionato \xE2\x9C\x93",
		"Selecionado \xE2\x9C\x93", "Selecionado \xE2\x9C\x93", "Выбрано \xE2\x9C\x93", "Wybrano \xE2\x9C\x93", "Seçildi \xE2\x9C\x93",
		"Geselecteerd \xE2\x9C\x93", "Vald \xE2\x9C\x93", "Valgt \xE2\x9C\x93", "Valgt \xE2\x9C\x93", "Valittu \xE2\x9C\x93",
		"Vybráno \xE2\x9C\x93", "Kiválasztva \xE2\x9C\x93", "Selectat \xE2\x9C\x93", "Επιλεγμένο \xE2\x9C\x93", "選択中 \xE2\x9C\x93",
		"선택됨 \xE2\x9C\x93", "已选择 \xE2\x9C\x93", "已選擇 \xE2\x9C\x93", "محدد \xE2\x9C\x93", "נבחר \xE2\x9C\x93",
		"चयनित \xE2\x9C\x93", "Dipilih \xE2\x9C\x93", "Đã chọn \xE2\x9C\x93"
	}},
	{{
		"Press \xE2\x95\xB3 to select", "Pulsa \xE2\x95\xB3 para elegir", "Appuyez sur \xE2\x95\xB3", "\xE2\x95\xB3 zum Wählen", "Premi \xE2\x95\xB3 per scegliere",
		"Pressione \xE2\x95\xB3", "Prima \xE2\x95\xB3", "Нажмите \xE2\x95\xB3", "Naciśnij \xE2\x95\xB3", "Seçmek için \xE2\x95\xB3",
		"Druk op \xE2\x95\xB3", "Tryck \xE2\x95\xB3", "Trykk \xE2\x95\xB3", "Tryk \xE2\x95\xB3", "Valitse \xE2\x95\xB3",
		"Stiskněte \xE2\x95\xB3", "Nyomj \xE2\x95\xB3 gombot", "Apasă \xE2\x95\xB3", "Πατήστε \xE2\x95\xB3", "\xE2\x95\xB3 で選択",
		"\xE2\x95\xB3 눌러 선택", "按 \xE2\x95\xB3 选择", "按 \xE2\x95\xB3 選擇", "اضغط \xE2\x95\xB3 للاختيار", "לחץ \xE2\x95\xB3 לבחירה",
		"चुनने के लिए \xE2\x95\xB3 दबाएँ", "Tekan \xE2\x95\xB3", "Nhấn \xE2\x95\xB3 để chọn"
	}},
	{{
		"Press \xE2\x95\xB3 to Clear", "Pulsa \xE2\x95\xB3 para borrar", "Appuyez sur \xE2\x95\xB3 pour vider", "\xE2\x95\xB3 zum Leeren", "Premi \xE2\x95\xB3 per svuotare",
		"Pressione \xE2\x95\xB3 para limpar", "Prima \xE2\x95\xB3 para limpar", "Нажмите \xE2\x95\xB3 для очистки", "Naciśnij \xE2\x95\xB3, aby wyczyścić", "Temizlemek için \xE2\x95\xB3",
		"Druk op \xE2\x95\xB3 om te wissen", "Tryck \xE2\x95\xB3 för att rensa", "Trykk \xE2\x95\xB3 for å tømme", "Tryk \xE2\x95\xB3 for at rydde", "Tyhjennä painamalla \xE2\x95\xB3",
		"Stiskněte \xE2\x95\xB3 pro vymazání", "Nyomj \xE2\x95\xB3 gombot a törléshez", "Apasă \xE2\x95\xB3 pentru golire", "Πατήστε \xE2\x95\xB3 για εκκαθάριση", "\xE2\x95\xB3 でキャッシュ削除",
		"\xE2\x95\xB3 눌러 캐시 삭제", "按 \xE2\x95\xB3 清理", "按 \xE2\x95\xB3 清理", "اضغط \xE2\x95\xB3 للمسح", "לחץ \xE2\x95\xB3 לניקוי",
		"साफ़ करने के लिए \xE2\x95\xB3 दबाएँ", "Tekan \xE2\x95\xB3 untuk Hapus", "Nhấn \xE2\x95\xB3 để xóa"
	}},
	{{
		"Press \xE2\x95\xB3", "Pulsa \xE2\x95\xB3", "Appuyez sur \xE2\x95\xB3", "\xE2\x95\xB3 drücken", "Premi \xE2\x95\xB3",
		"Pressione \xE2\x95\xB3", "Prima \xE2\x95\xB3", "Нажмите \xE2\x95\xB3", "Naciśnij \xE2\x95\xB3", "\xE2\x95\xB3 Basın",
		"Druk op \xE2\x95\xB3", "Tryck \xE2\x95\xB3", "Trykk \xE2\x95\xB3", "Tryk \xE2\x95\xB3", "Paina \xE2\x95\xB3",
		"Stiskněte \xE2\x95\xB3", "Nyomj \xE2\x95\xB3", "Apasă \xE2\x95\xB3", "Πατήστε \xE2\x95\xB3", "\xE2\x95\xB3 を押す",
		"\xE2\x95\xB3 누르기", "按 \xE2\x95\xB3", "按 \xE2\x95\xB3", "اضغط \xE2\x95\xB3", "לחץ \xE2\x95\xB3",
		"\xE2\x95\xB3 दबाएँ", "Tekan \xE2\x95\xB3", "Nhấn \xE2\x95\xB3"
	}},
	// Detailed Settings Subtitles (Interface, Playback, Screensaver, System)
	{{
		"Stremio account currently linked to this PS4",
		"Cuenta de Stremio vinculada actualmente a esta PS4",
		"Compte Stremio actuellement lié à cette PS4",
		"Aktuell mit dieser PS4 verknüpftes Stremio-Konto",
		"Account Stremio attualmente collegato a questa PS4",
		"Conta Stremio atualmente vinculada a este PS4",
		"Conta Stremio atualmente associada a esta PS4",
		"Аккаунт Stremio, привязанный к этой PS4",
		"Konto Stremio aktualnie powiązane z tym PS4",
		"Bu PS4'e bağlı mevcut Stremio hesabı",
		"Stremio-account momenteel gekoppeld aan deze PS4",
		"Stremio-konto som är kopplat till denna PS4",
		"Stremio-konto som er koblet til denne PS4",
		"Stremio-konto knyttet til denne PS4",
		"Tähän PS4-konsoliin yhdistetty Stremio-tili",
		"Účet Stremio aktuálně propojený s touto PS4",
		"A PS4-hez jelenleg társított Stremio-fiók",
		"Contul Stremio conectat în prezent la acest PS4",
		"Λογαριασμός Stremio συνδεδεμένος σε αυτό το PS4",
		"このPS4に現在リンクされているStremioアカウント",
		"현재 이 PS4에 연결된 Stremio 계정",
		"当前绑定到此 PS4 的 Stremio 账号",
		"目前綁定到此 PS4 的 Stremio 帳號",
		"حساب Stremio المرتبط حالياً بجهاز PS4 هذا",
		"חשבון Stremio המקושר כעת ל-PS4 זה",
		"इस PS4 से वर्तमान में जुड़ा Stremio खाता",
		"Akun Stremio yang saat ini tertaut ke PS4 ini",
		"Tài khoản Stremio hiện đang liên kết với PS4 này"
	}},
	{{
		"Clears saved credentials and returns to QR login",
		"Borra las credenciales guardadas y vuelve al inicio por QR",
		"Efface les identifiants enregistrés et revient à la connexion QR",
		"Löscht gespeicherte Zugangsdaten und kehrt zum QR-Login zurück",
		"Cancella le credenziali salvate e torna al login QR",
		"Limpa as credenciais salvas e retorna ao login por QR",
		"Limpa as credenciais guardadas e regressa ao login QR",
		"Удаляет сохранённые данные и возвращает ко входу по QR-коду",
		"Czyści zapisane dane logowania i wraca do logowania QR",
		"Kayıtlı bilgileri siler ve QR giriş ekranına döner",
		"Wist opgeslagen gegevens en keert terug naar QR-login",
		"Rensar sparade uppgifter och återgår till QR-inloggning",
		"Fjerner lagrede opplysninger og går tilbake til QR-innlogging",
		"Rydder gemte oplysninger og vender tilbage til QR-login",
		"Tyhjentää tallennetut tiedot ja palaa QR-kirjautumiseen",
		"Vymaže uložené údaje a vrátí se k přihlášení pomocí QR",
		"Törli a mentett adatokat és visszatér a QR-bejelentkezéshez",
		"Șterge datele salvate și revine la autentificarea prin QR",
		"Διαγράφει τα στοιχεία σύνδεσης και επιστρέφει στην είσοδο QR",
		"保存された認証情報を消去しQRログイン画面に戻ります",
		"저장된 로그인 정보를 삭제하고 QR 로그인으로 돌아갑니다",
		"清除已保存的登录凭证并返回二维码登录界面",
		"清除已儲存的登入憑證並返回 QR 碼登入畫面",
		"يمسح بيانات الدخول المحفوظة ويعود لشاشة رمز QR",
		"מוחק פרטי התחברות שמורים וחוזר להתחברות QR",
		"सहेजे गए लॉगिन डेटा को हटाता है और QR लॉगिन पर लौटता है",
		"Menghapus kredensial tersimpan dan kembali ke login QR",
		"Xóa thông tin đăng nhập đã lưu và quay lại màn hình QR"
	}},
	{{
		"Global interface scaling across all menus (50% \xE2\x80\x93 130%)",
		"Escalado global de la interfaz en todos los menús (50% \xE2\x80\x93 130%)",
		"Mise à l'échelle globale de l'interface (50% \xE2\x80\x93 130%)",
		"Globale Skalierung der Benutzeroberfläche (50% \xE2\x80\x93 130%)",
		"Ridimensionamento globale dell'interfaccia (50% \xE2\x80\x93 130%)",
		"Escala global da interface em todos os menus (50% \xE2\x80\x93 130%)",
		"Escala global da interface em todos os menus (50% \xE2\x80\x93 130%)",
		"Глобальный масштаб интерфейса во всех меню (50% \xE2\x80\x93 130%)",
		"Globalne skalowanie interfejsu we wszystkich menu (50% \xE2\x80\x93 130%)",
		"Tüm menülerde genel arayüz ölçeklendirme (%50 \xE2\x80\x93 %130)",
		"Globale interfaceschaal voor alle menu's (50% \xE2\x80\x93 130%)",
		"Global gränssnittsskala i alla menyer (50% \xE2\x80\x93 130%)",
		"Global grensesnittskalering i alle menyer (50% \xE2\x80\x93 130%)",
		"Global brugerfladeskalering i alle menuer (50% \xE2\x80\x93 130%)",
		"Käyttöliittymän yleinen skaalaus kaikissa valikoissa (50% \xE2\x80\x93 130%)",
		"Globální měřítko rozhraní ve všech nabídkách (50% \xE2\x80\x93 130%)",
		"Globális felületméretezés minden menüben (50% \xE2\x80\x93 130%)",
		"Scalare globală a interfeței în toate meniurile (50% \xE2\x80\x93 130%)",
		"Γενική κλίμακα διεπαφής σε όλα τα μενού (50% \xE2\x80\x93 130%)",
		"全メニュー共通のインターフェース表示倍率 (50% \xE2\x80\x93 130%)",
		"모든 메뉴의 전체 인터페이스 크기 조절 (50% \xE2\x80\x93 130%)",
		"所有菜单的全局界面缩放比例 (50% \xE2\x80\x93 130%)",
		"所有選單的全域介面縮放比例 (50% \xE2\x80\x93 130%)",
		"مقياس الواجهة العام في جميع القوائم (50% \xE2\x80\x93 130%)",
		"קנה מידה כללי של הממשק בכל התפריטים (50% \xE2\x80\x93 130%)",
		"सभी मेनू में ग्लोबल इंटरफ़ेस स्केलिंग (50% \xE2\x80\x93 130%)",
		"Skala antarmuka global di semua menu (50% \xE2\x80\x93 130%)",
		"Tỷ lệ giao diện chung cho mọi menu (50% \xE2\x80\x93 130%)"
	}},
	{{
		"Poster and row scaling specifically for the Home tab (50% \xE2\x80\x93 130%)",
		"Escalado de pósters y filas para la pestaña Inicio (50% \xE2\x80\x93 130%)",
		"Échelle des affiches et rangées pour l'accueil (50% \xE2\x80\x93 130%)",
		"Poster- und Reihenskalierung für den Startbildschirm (50% \xE2\x80\x93 130%)",
		"Scala locandine e righe per la schermata Home (50% \xE2\x80\x93 130%)",
		"Escala de pôsteres e fileiras para a aba Início (50% \xE2\x80\x93 130%)",
		"Escala de cartazes e linhas para o separador Início (50% \xE2\x80\x93 130%)",
		"Масштаб постеров и рядов на главном экране (50% \xE2\x80\x93 130%)",
		"Skalowanie plakatów i rzędów na ekranie głównym (50% \xE2\x80\x93 130%)",
		"Ana sekme için poster ve satır ölçeklendirme (%50 \xE2\x80\x93 %130)",
		"Poster- en rijschaal specifiek voor het startscherm (50% \xE2\x80\x93 130%)",
		"Affisch- och radskala specifikt för hemfliken (50% \xE2\x80\x93 130%)",
		"Plakat- og radskalering for hjem-fanen (50% \xE2\x80\x93 130%)",
		"Plakat- og rækkeskalering for startfanen (50% \xE2\x80\x93 130%)",
		"Julisteiden ja rivien skaalaus Koti-välilehdellä (50% \xE2\x80\x93 130%)",
		"Měřítko plakátů a řádků na domovské obrazovce (50% \xE2\x80\x93 130%)",
		"Poszterek és sorok méretezése a Kezdőlapon (50% \xE2\x80\x93 130%)",
		"Scalarea posterelor și rândurilor pentru fila Acasă (50% \xE2\x80\x93 130%)",
		"Κλίμακα αφισών και σειρών στην Αρχική (50% \xE2\x80\x93 130%)",
		"ホーム画面専用のポスター・行サイズ倍率 (50% \xE2\x80\x93 130%)",
		"홈 탭 전용 포스터 및 행 크기 조절 (50% \xE2\x80\x93 130%)",
		"专门针对首页标签的海报与行高缩放 (50% \xE2\x80\x93 130%)",
		"專門針對首頁分頁的海報與列高縮放 (50% \xE2\x80\x93 130%)",
		"مقياس الملصقات والصفوف للشاشة الرئيسية (50% \xE2\x80\x93 130%)",
		"קנה מידה של פוסטרים ושורות במסך הבית (50% \xE2\x80\x93 130%)",
		"होम टैब के लिए पोस्टर और पंक्ति स्केलिंग (50% \xE2\x80\x93 130%)",
		"Skala poster dan baris khusus tab Beranda (50% \xE2\x80\x93 130%)",
		"Tỷ lệ áp phích và hàng riêng cho tab Trang chủ (50% \xE2\x80\x93 130%)"
	}},
	{{
		"Select from 15 prebuilt themes or 5 customizable slots",
		"Elige entre 15 temas predefinidos o 5 ranuras personalizables",
		"Choisissez parmi 15 thèmes prédéfinis ou 5 emplacements personnalisables",
		"Aus 15 Vorlagen oder 5 anpassbaren Themenplätzen wählen",
		"Scegli tra 15 temi predefiniti o 5 slot personalizzabili",
		"Escolha entre 15 temas prontos ou 5 espaços personalizáveis",
		"Escolha entre 15 temas predefinidos ou 5 espaços personalizáveis",
		"Выберите из 15 готовых тем или 5 настраиваемых слотов",
		"Wybierz z 15 gotowych motywów lub 5 własnych slotów",
		"15 hazır temadan veya 5 özelleştirilebilir yuvadan seçin",
		"Kies uit 15 standaardthema's of 5 aanpasbare slots",
		"Välj bland 15 färdiga teman eller 5 anpassningsbara platser",
		"Velg blant 15 ferdige temaer eller 5 tilpassbare plasser",
		"Vælg mellem 15 færdige temaer eller 5 tilpasselige pladser",
		"Valitse 15 valmiista teemasta tai 5 muokattavasta paikasta",
		"Vyberte z 15 přednastavených motivů nebo 5 vlastních slotů",
		"Válassz 15 kész téma vagy 5 egyéni mentési hely közül",
		"Alege dintre 15 teme predefinite sau 5 sloturi personalizabile",
		"Επιλέξτε από 15 έτοιμα θέματα ή 5 προσαρμοζόμενες θέσεις",
		"15種類のプリセットテーマと5つのカスタムスロットから選択",
		"15개 기본 테마 또는 5개 커스텀 슬롯 중에서 선택",
		"从 15 款内置主题或 5 个自定义主题槽位中选择",
		"從 15 款內建主題或 5 個自訂主題槽位中選擇",
		"اختر من بين 15 سمة جاهزة أو 5 فتحات مخصصة",
		"בחר מתוך 15 ערכות נושא מובנות או 5 מותאמות אישית",
		"15 प्रीबिल्ट थीम या 5 कस्टम स्लॉट में से चुनें",
		"Pilih dari 15 tema bawaan atau 5 slot kustom",
		"Chọn từ 15 giao diện có sẵn hoặc 5 ô tùy chỉnh"
	}},
	{{
		"Open color wheel & RGB sliders to customize background, cards, and trim",
		"Abre la rueda de color y controles para personalizar fondo, tarjetas y bordes",
		"Ouvrir la roue chromatique pour personnaliser le fond, les cartes et les bordures",
		"Farbrad öffnen, um Hintergrund, Karten und Rahmen anzupassen",
		"Apri la ruota colori per personalizzare sfondo, schede e bordi",
		"Abra a roda de cores para personalizar fundo, cartões e bordas",
		"Abra a roda de cores para personalizar fundo, cartões e molduras",
		"Откройте цветовой круг для настройки фона, карточек и рамок",
		"Otwórz koło kolorów, aby dostosować tło, karty i obramowanie",
		"Arka plan, kartlar ve kenarlıkları özelleştirmek için renk çarkını açın",
		"Open kleurenwiel om achtergrond, kaarten en randen aan te passen",
		"Öppna färghjulet för att anpassa bakgrund, kort och kantlinjer",
		"Åpne fargehjulet for å tilpasse bakgrunn, kort og kanter",
		"Åbn farvehjulet for at tilpasse baggrund, kort og kanter",
		"Avaa väriympyrä muokataksesi taustaa, kortteja ja reunuksia",
		"Otevřete barevné kolo pro úpravu pozadí, karet a ohraničení",
		"Nyisd meg a színkereket a háttér, kártyák és szegélyek testreszabásához",
		"Deschide roata de culori pentru a personaliza fundalul, cardurile și chenarul",
		"Ανοίξτε τον τροχό χρωμάτων για προσαρμογή φόντου, καρτών και περιγράμματος",
		"カラーホイールを開いて背景・カード・枠線の色を自由にカスタマイズ",
		"컬러 휠을 열어 배경, 카드 및 테두리 색상을 커스터마이징",
		"打开色轮调色板自定义背景、卡片与高亮边框颜色",
		"打開色輪調色盤自訂背景、卡片與高亮邊框顏色",
		"افتح عجلة الألوان لتخصيص الخلفية والبطاقات والحواف",
		"פתח את גלגל הצבעים להתאמת רקע, כרטיסים ומסגרות",
		"पृष्ठभूमि, कार्ड और बॉर्डर को कस्टमाइज़ करने के लिए कलर व्हील खोलें",
		"Buka roda warna untuk menyesuaikan latar, kartu, dan tepi",
		"Mở bảng màu để tùy chỉnh nền, thẻ và đường viền"
	}},
	{{
		"Applies a custom text color override across all screens and themes",
		"Aplica un color de texto personalizado en todas las pantallas y temas",
		"Applique une couleur de texte personnalisée sur tous les écrans et thèmes",
		"Wendet eine eigene Textfarbe auf alle Bildschirme und Themen an",
		"Applica un colore del testo personalizzato su tutte le schermate e i temi",
		"Aplica uma cor de texto personalizada em todas as telas e temas",
		"Aplica uma cor de texto personalizada em todos os ecrãs e temas",
		"Применяет выбранный цвет текста на всех экранах и во всех темах",
		"Stosuje wybrany kolor tekstu na wszystkich ekranach i w motywach",
		"Tüm ekranlarda ve temalarda özel metin rengi uygular",
		"Past een aangepaste tekstkleur toe op alle schermen en thema's",
		"Tillämpar en egen textfärg på alla skärmar och teman",
		"Bruker en egendefinert tekstfarge på alle skjermer og temaer",
		"Anvender en brugerdefineret tekstfarve på alle skærme og temaer",
		"Käyttää valittua tekstin väriä kaikissa näkymissä ja teemoissa",
		"Použije vlastní barvu textu na všech obrazovkách a ve všech motivech",
		"Egyéni szövegszínt alkalmaz minden képernyőn és témában",
		"Aplică o culoare personalizată textului în toate ecranele și temele",
		"Εφαρμόζει προσαρμοσμένο χρώμα κειμένου σε όλες τις οθόνες",
		"全画面・全テーマに共通のカスタム文字色を適用します",
		"모든 화면과 테마에 사용자 지정 텍스트 색상을 적용합니다",
		"在所有屏幕和主题中应用自定义全局文字颜色",
		"在所有畫面和主題中套用自訂全域文字顏色",
		"يطبق لون نص مخصص في جميع الشاشات والسمات",
		"מחיל צבע טקסט מותאם אישית בכל המסכים וערכות הנושא",
		"सभी स्क्रीन और थीम पर कस्टम टेक्स्ट रंग लागू करता है",
		"Menerapkan warna teks kustom di semua layar dan tema",
		"Áp dụng màu chữ tùy chỉnh trên mọi màn hình và giao diện"
	}},
	{{
		"Preferred resolution when selecting streams",
		"Resolución preferida al seleccionar fuentes de vídeo",
		"Résolution préférée lors de la sélection des flux",
		"Bevorzugte Auflösung bei der Stream-Auswahl",
		"Risoluzione preferita nella selezione dei flussi",
		"Resolução preferida ao selecionar transmissões",
		"Resolução preferida ao selecionar transmissões",
		"Предпочтительное разрешение при выборе потока",
		"Preferowana rozdzielczość przy wyborze strumieni",
		"Akış seçerken tercih edilen çözünürlük",
		"Voorkeursresolutie bij het selecteren van streams",
		"Föredragen upplösning vid val av strömmar",
		"Foretrukket oppløsning ved valg av strømmer",
		"Foretrukken opløsning ved valg af streams",
		"Ensisijainen tarkkuus suoratoistoa valittaessa",
		"Preferované rozlišení při výběru streamů",
		"Előnyben részesített felbontás adatfolyam választásakor",
		"Rezoluția preferată la selectarea fluxurilor",
		"Προτιμώμενη ανάλυση κατά την επιλογή ροών",
		"ストリーム選択時の優先解像度",
		"스트림 선택 시 선호하는 해상도",
		"选择播放源时的首选清晰度",
		"選擇播放源時的首選畫質",
		"الدقة المفضلة عند اختيار البث",
		"רזולוציה מועדפת בעת בחירת מקור שידור",
		"स्ट्रीम चुनते समय पसंदीदा रिज़ॉल्यूशन",
		"Resolusi pilihan saat memilih stream",
		"Độ phân giải ưu tiên khi chọn luồng phát"
	}},
	{{
		"Automatically resume or ask when opening a watched title",
		"Reanudar automáticamente o preguntar al abrir un título visto",
		"Reprendre automatiquement ou demander à l'ouverture d'un titre",
		"Automatisch fortsetzen oder fragen beim Öffnen eines Titels",
		"Riprendi automaticamente o chiedi all'apertura di un titolo",
		"Retomar automaticamente ou perguntar ao abrir um título",
		"Retomar automaticamente ou perguntar ao abrir um título",
		"Автоматически продолжать или спрашивать при открытии",
		"Automatycznie wznawiaj lub pytaj przy otwieraniu tytułu",
		"İzlenen bir içeriği açarken otomatik devam et veya sor",
		"Automatisch hervatten of vragen bij het openen van een titel",
		"Återuppta automatiskt eller fråga vid öppning av titel",
		"Fortsett automatisk eller spør ved åpning av en tittel",
		"Genoptag automatisk eller spørg ved åbning af en titel",
		"Jatka automaattisesti tai kysy avattaessa katsottua nimikettä",
		"Automaticky pokračovat nebo se zeptat při otevření titulu",
		"Automatikus folytatás vagy rákérdezés megtekintett címnél",
		"Reia automat sau întreabă la deschiderea unui titlu vizionat",
		"Αυτόματη συνέχιση ή ερώτηση κατά το άνοιγμα τίτλου",
		"視聴途中の作品を開く際に自動再開するか確認します",
		"시청하던 콘텐츠를 열 때 자동 이어보기 또는 물어보기",
		"打开已观看过的影片时自动续播或询问",
		"打開已觀看過的影片時自動續播或詢問",
		"الاستئناف تلقائياً أو السؤال عند فتح عمل تمت مشاهدته",
		"המשך אוטומטית או שאל בעת פתיחת כותר שנצפה",
		"देखे गए शीर्षक को खोलते समय स्वतः शुरू करें या पूछें",
		"Lanjutkan otomatis atau tanya saat membuka judul",
		"Tự động phát tiếp hoặc hỏi khi mở phim đang xem dở"
	}},
	{{
		"Automatically start the next episode when a series episode finishes",
		"Iniciar automáticamente el siguiente episodio al terminar uno",
		"Lancer automatiquement l'épisode suivant à la fin d'un épisode",
		"Nächste Folge automatisch starten, wenn eine Episode endet",
		"Avvia automaticamente l'episodio successivo al termine",
		"Iniciar automaticamente o próximo episódio ao terminar",
		"Iniciar automaticamente o próximo episódio ao terminar",
		"Автоматически запускать следующую серию по окончании",
		"Automatycznie rozpocznij kolejny odcinek po zakończeniu",
		"Bir bölüm bittiğinde sonraki bölümü otomatik başlat",
		"Start automatisch de volgende aflevering wanneer een aflevering eindigt",
		"Starta automatiskt nästa avsnitt när ett avsnitt tar slut",
		"Start neste episode automatisk når en episode er ferdig",
		"Start automatisk næste afsnit, når et afsnit slutter",
		"Käynnistä seuraava jakso automaattisesti edellisen päättyessä",
		"Automaticky spustit další epizodu po skončení aktuální",
		"Következő epizód automatikus indítása a rész végén",
		"Pornește automat episodul următor la finalul episodului curent",
		"Αυτόματη έναρξη του επόμενου επεισοδίου μετά το τέλος",
		"エピソード終了時に次のエピソードを自動再生します",
		"에피소드가 끝나면 다음 에피소드를 자동으로 재생합니다",
		"当前剧集播放结束时自动播放下一集",
		"目前劇集播放結束時自動播放下一集",
		"بدء الحلقة التالية تلقائياً عند انتهاء الحلقة الحالية",
		"הפעל אוטומטית את הפרק הבא בסיום פרק",
		"एपिसोड समाप्त होने पर अगला एपिसोड स्वतः शुरू करें",
		"Mulai episode berikutnya secara otomatis saat selesai",
		"Tự động phát tập tiếp theo khi kết thúc tập hiện tại"
	}},
	{{
		"Scale on-screen subtitles during video playback",
		"Tamaño de los subtítulos en pantalla durante la reproducción",
		"Taille des sous-titres à l'écran pendant la lecture",
		"Größe der Untertitel während der Videowiedergabe",
		"Dimensione dei sottotitoli durante la riproduzione video",
		"Tamanho das legendas na tela durante a reprodução",
		"Tamanho das legendas no ecrã durante a reprodução",
		"Размер субтитров на экране во время воспроизведения",
		"Rozmiar napisów na ekranie podczas odtwarzania wideo",
		"Video oynatma sırasında ekrandaki altyazı boyutu",
		"Grootte van ondertitels tijdens het afspelen van video",
		"Skala undertexter på skärmen under videouppspelning",
		"Størrelse på undertekster under videoavspilling",
		"Størrelse på undertekster under videoafspilning",
		"Tekstityksen koko videon toiston aikana",
		"Velikost titulků na obrazovce během přehrávání",
		"Feliratok mérete videólejátszás közben",
		"Dimensiunea subtitrărilor pe ecran în timpul redării",
		"Μέγεθος υποτίτλων κατά την αναπαραγωγή βίντεο",
		"動画再生中の字幕サイズを調整します",
		"비디오 재생 중 화면 자막 크기를 조절합니다",
		"视频播放时屏幕字幕的缩放大小",
		"影片播放時螢幕字幕的縮放大小",
		"حجم الترجمة على الشاشة أثناء تشغيل الفيديو",
		"גודל הכתוביות על המסך בזמן ניגון וידאו",
		"वीडियो प्लेबैक के दौरान स्क्रीन पर सबटाइटल का आकार",
		"Ukuran subtitle di layar saat pemutaran video",
		"Kích thước phụ đề trên màn hình khi phát video"
	}},
	{{
		"Choose text color and high-contrast outline/box style",
		"Elige el color del texto y el estilo de borde de alto contraste",
		"Choisissez la couleur du texte et le style de contour à fort contraste",
		"Textfarbe und kontrastreichen Rahmen-/Hintergrundstil wählen",
		"Scegli il colore del testo e lo stile del bordo ad alto contrasto",
		"Escolha a cor do texto e o estilo de contorno de alto contraste",
		"Escolha a cor do texto e o estilo de contorno de alto contraste",
		"Выберите цвет текста и стиль контрастной обводки или фона",
		"Wybierz kolor tekstu i styl kontrastowego obramowania",
		"Metin rengini ve yüksek kontrastlı kenarlık/kutu stilini seçin",
		"Kies tekstkleur en contrastrijke rand- of achtergrondsstijl",
		"Välj textfärg och kontrastrik kontur- eller bakgrundsstil",
		"Velg tekstfarge og kontrastrik omriss- eller boksstil",
		"Vælg tekstfarve og kontrastrig kontur- eller boksstil",
		"Valitse tekstin väri ja korkeakontrastinen reunus- tai taustatyyli",
		"Vyberte barvu textu a styl kontrastního obrysu nebo pozadí",
		"Válaszd ki a szövegszínt és a kontrasztos körvonal/doboz stílust",
		"Alege culoarea textului și stilul conturului cu contrast ridicat",
		"Επιλέξτε χρώμα κειμένου και στυλ περιγράμματος υψηλής αντίθεσης",
		"字幕の文字色と高コントラストな縁取り・背景ボックスを選択",
		"자막 텍스트 색상과 고대비 외곽선/배경 박스 스타일 선택",
		"选择字幕文字颜色与高对比度描边/底框样式",
		"選擇字幕文字顏色與高對比度描邊/底框樣式",
		"اختر لون النص ونمط الإطار عالي التباين",
		"בחר צבע טקסט וסגנון מסגרת/רקע בניגודיות גבוהה",
		"टेक्स्ट का रंग और हाई-कॉन्ट्रास्ट आउटलाइन/बॉक्स शैली चुनें",
		"Pilih warna teks dan gaya garis tepi/kotak kontras tinggi",
		"Chọn màu chữ và kiểu viền/hộp nền độ tương phản cao"
	}},
	{{
		"Shift subtitle synchronization backward or forward",
		"Ajusta la sincronización de subtítulos hacia atrás o adelante",
		"Décaler la synchronisation des sous-titres en arrière ou en avant",
		"Untertitel-Synchronisation vor- oder zurückverschieben",
		"Sposta la sincronizzazione dei sottotitoli indietro o avanti",
		"Ajuste a sincronização das legendas para trás ou para frente",
		"Ajuste a sincronização das legendas para trás ou para a frente",
		"Сдвиг синхронизации субтитров назад или вперёд",
		"Przesuń synchronizację napisów do tyłu lub do przodu",
		"Altyazı senkronizasyonunu ileri veya geri kaydırın",
		"Verschuif ondertitelsynchronisatie achteruit of vooruit",
		"Justera undertextsynkronisering bakåt eller framåt",
		"Juster undertekstsynkronisering bakover eller fremover",
		"Forskyd undertekstsynkronisering bagud eller fremad",
		"Siirrä tekstityksen ajoitusta taaksepäin tai eteenpäin",
		"Posunout synchronizaci titulků dozadu nebo dopředu",
		"Felirat szinkronizálásának eltolása előre vagy hátra",
		"Decalează sincronizarea subtitrării înapoi sau înainte",
		"Μετατόπιση συγχρονισμού υποτίτλων πίσω ή μπροστά",
		"字幕の表示タイミングを前後に微調整します",
		"자막 싱크 타이밍을 앞뒤로 미세 조정합니다",
		"向前或向后微调字幕时间轴同步",
		"向前或向後微調字幕時間軸同步",
		"تقديم أو تأخير مزامنة الترجمة",
		"הזז את סנכרון הכתוביות אחורה או קדימה",
		"सबटाइटल सिंक्रनाइज़ेशन को पीछे या आगे शिफ्ट करें",
		"Geser sinkronisasi subtitle mundur atau maju",
		"Chỉnh sớm hoặc trễ thời gian hiển thị phụ đề"
	}},
	{{
		"Show screensaver after controller inactivity",
		"Mostrar protector de pantalla tras inactividad del mando",
		"Afficher l'économiseur d'écran après inactivité de la manette",
		"Bildschirmschoner nach Controller-Inaktivität anzeigen",
		"Mostra salvaschermo dopo inattività del controller",
		"Mostrar protetor de tela após inatividade do controle",
		"Mostrar proteção de ecrã após inatividade do comando",
		"Включать заставку при бездействии геймпада",
		"Pokaż wygaszacz ekranu po bezczynności kontrolera",
		"Kontrolcü boşta kaldığında ekran koruyucuyu göster",
		"Toon screensaver na inactiviteit van de controller",
		"Visa skärmsläckare efter kontrollinaktivitet",
		"Vis skjermsparer etter kontrollerinaktivitet",
		"Vis pauseskærm efter controller-inaktivitet",
		"Näytä näytönsäästäjä ohjaimen ollessa käyttämättä",
		"Zobrazit spořič obrazovky při nečinnosti ovladače",
		"Képernyőkímélő megjelenítése a kontroller tétlensége után",
		"Afișează screensaverul după inactivitatea controllerului",
		"Εμφάνιση προφύλαξης οθόνης μετά από αδράνεια χειριστηρίου",
		"コントローラー無操作時にスクリーンセーバーを起動します",
		"컨트롤러 미사용 시 화면 보호기를 표시합니다",
		"手柄无操作一段时间后自动启动屏幕保护程序",
		"手把無操作一段時間後自動啟動螢幕保護程式",
		"إظهار شاشة التوقف بعد عدم استخدام وحدة التحكم",
		"הצג שומר מסך לאחר חוסר פעילות בשלט",
		"कंट्रोलर निष्क्रिय रहने पर स्क्रीनसेवर दिखाएँ",
		"Tampilkan screensaver setelah stik tidak aktif",
		"Hiện trình bảo vệ màn hìnhเมื่อ tay cầm không hoạt động"
	}},
	{{
		"Pause marathon playback after consecutive episodes",
		"Pausar la reproducción continua tras varios episodios seguidos",
		"Mettre en pause après plusieurs épisodes consécutifs",
		"Wiedergabe nach mehreren Folgen in Serie pausieren",
		"Metti in pausa dopo diversi episodi consecutivi",
		"Pausar a maratona após episódios consecutivos",
		"Pausar a reprodução após episódios consecutivos",
		"Приостанавливать просмотр после нескольких серий подряд",
		"Wstrzymaj odtwarzanie po kilku odcinkach z rzędu",
		"Ardışık bölümlerden sonra oynatmayı duraklat",
		"Pauzeer afspelen na opeenvolgende afleveringen",
		"Pausa uppspelning efter flera avsnitt i rad",
		"Sett avspilling på pause etter flere episoder på rad",
		"Sæt afspilning på pause efter flere afsnit i træk",
		"Keskeytä toisto usean peräkkäisen jakson jälkeen",
		"Pozastavit přehrávání po několika epizodách v řadě",
		"Lejátszás szüneteltetése több egymást követő rész után",
		"Pune pauză după mai multe episoade consecutive",
		"Παύση αναπαραγωγής μετά από συνεχόμενα επεισόδια",
		"連続視聴時に一定話数ごとで確認を表示します",
		"연속 시청 시 일정 에피소드 후 재생을 일시정지합니다",
		"连续观看多集后弹出“仍在观看？”确认提示",
		"連續觀看多集後彈出「仍在觀看？」確認提示",
		"إيقاف التشغيل مؤقتاً بعد عدة حلقات متتالية",
		"השהה צפייה רציפה לאחר מספר פרקים ברצף",
		"लगातार कई एपिसोड के बाद प्लेबैक रोकें",
		"Jeda pemutaran maraton setelah beberapa episode beruntun",
		"Tạm dừng phát sau nhiều tập liên tiếp"
	}},
	{{
		"Cycle 100 curated cinema stills or deep-space photography",
		"Alterna entre 100 fotogramas de cine o fotografía del espacio profundo",
		"Alterner 100 images de cinéma ou photographies de l'espace profond",
		"Wechselt zwischen 100 Film-Stills oder Weltraumfotografien",
		"Alterna 100 fotogrammi cinematografici o fotografie dello spazio",
		"Alterne entre 100 cenas de cinema ou fotografias do espaço",
		"Alterne entre 100 cenas de cinema ou fotografias do espaço",
		"Цикл из 100 кинокадров или фотографий глубокого космоса",
		"Przełączaj 100 kadrów filmowych lub zdjęć kosmosu",
		"100 seçkin sinema karesi veya derin uzay fotoğrafı arasında geçiş yap",
		"Wissel tussen 100 filmstills of ruimtefotografie",
		"Växla mellan 100 filmbilder eller rymdfotografier",
		"Veksle mellom 100 filmbilder eller romfotografier",
		"Skift mellem 100 filmbilleder eller rumfotografier",
		"Vaihda 100 elokuvakuvan tai syvän avaruuden valokuvan välillä",
		"Střídat 100 filmových snímků nebo fotografií vesmíru",
		"Váltás 100 válogatott filmkocka vagy űrfotó között",
		"Alternează 100 de cadre cinematografice sau fotografii cosmice",
		"Εναλλαγή 100 κινηματογραφικών καρέ ή φωτογραφιών διαστήματος",
		"厳選された100枚の映画スチールまたは深宇宙フォトを表示",
		"엄선된 100장의 시네마 스틸컷 또는 우주 사진 순환 표시",
		"轮播 100 张精选电影剧照或深空星云摄影作品",
		"輪播 100 張精選電影劇照或深空星雲攝影作品",
		"التبديل بين 100 لقطة سينمائية أو صور الفضاء العميق",
		"החלף בין 100 תמונות קולנוע או צילומי חלל עמוק",
		"100 चुनिंदा सिनेमा स्टिल्स या अंतरिक्ष फ़ोटो दिखाएँ",
		"Putar 100 foto sinema pilihan atau fotografi luar angkasa",
		"Luân phiên 100 ảnh điện ảnh hoặc ảnh vũ trụ sắc nét"
	}},
	{{
		"100 Space & Nebulae", "100 Espacio y nebulosas", "100 Espace et nébuleuses", "100 Weltraum & Nebel", "100 Spazio e nebulose",
		"100 Espaço e nebulosas", "100 Espaço e nebulosas", "100 Космос и туманности", "100 Kosmos i mgławice", "100 Uzay ve Bulutsular",
		"100 Ruimte & nevels", "100 Rymd & nebulosor", "100 Rom og tåker", "100 Rummet & tåger", "100 Avaruus ja sumut",
		"100 Vesmír a mlhoviny", "100 Világűr és ködök", "100 Spațiu și nebuloase", "100 Διάστημα & Νεφελώματα", "100枚の宇宙・星雲",
		"100장 우주 & 성운", "100 张深空与星云", "100 張深空與星雲", "100 فضاء وسدم", "100 חלל וערפיליות",
		"100 अंतरिक्ष और निहारिकाएँ", "100 Luar Angkasa & Nebula", "100 Vũ trụ & Tinh vân"
	}},
	{{
		"100 Cinema Stills", "100 Fotogramas de cine", "100 Images de cinéma", "100 Film-Stills", "100 Fotogrammi cinema",
		"100 Cenas de cinema", "100 Cenas de cinema", "100 Кинокадров", "100 Kadrów filmowych", "100 Sinema Karesi",
		"100 Filmstills", "100 Filmbilder", "100 Filmbilder", "100 Filmbilleder", "100 Elokuvakuvaa",
		"100 Filmových snímků", "100 Filmkocka", "100 Cadre de cinema", "100 Κινηματογραφικά Καρέ", "100枚のシネマスチール",
		"100장 시네마 스틸컷", "100 张电影剧照", "100 張電影劇照", "100 لقطة سينمائية", "100 תמונות קולנוע",
		"100 सिनेमा स्टिल्स", "100 Foto Sinema", "100 Ảnh điện ảnh"
	}},
	{{
		"Dim or brighten screensaver photography",
		"Atenúa o ilumina las fotografías del protector de pantalla",
		"Assombrir ou éclaircir les photos de l'économiseur d'écran",
		"Fotos des Bildschirmschoners abdunkeln oder aufhellen",
		"Attenua o illumina le foto del salvaschermo",
		"Escurecer ou clarear as fotos do protetor de tela",
		"Escurecer ou iluminar as fotos da proteção de ecrã",
		"Затемнение или осветление фотографий заставки",
		"Przyciemnij lub rozjaśnij zdjęcia wygaszacza ekranu",
		"Ekran koruyucu fotoğraflarını karartın veya aydınlatın",
		"Dim of verhelder de foto's van de screensaver",
		"Dämpa eller gör skärmsläckarens foton ljusare",
		"Demp eller gjør skjermsparerbildene lysere",
		"Dæmp eller gør pauseskærmens billeder lysere",
		"Himmennä tai kirkasta näytönsäästäjän kuvia",
		"Ztmavit nebo zesvětlit fotografie spořiče obrazovky",
		"Képernyőkímélő fotók sötétítése vagy világosítása",
		"Întunecă sau luminează fotografiile screensaverului",
		"Μειώστε ή αυξήστε τη φωτεινότητα της προφύλαξης οθόνης",
		"スクリーンセーバー画像の明るさを調整します",
		"화면 보호기 사진의 밝기를 조절합니다",
		"调暗或调亮屏幕保护程序的图像亮度",
		"調暗或調亮螢幕保護程式的圖像亮度",
		"تعتيم أو تفتيح صور شاشة التوقف",
		"עמעם או הבהר את תמונות שומר המסך",
		"स्क्रीनसेवर फ़ोटो की चमक कम या ज़्यादा करें",
		"Redupkan atau cerahkan foto screensaver",
		"Làm tối hoặc sáng ảnh trình bảo vệ màn hình"
	}},
	{{
		"Immediately preview the active screensaver mode",
		"Vista previa inmediata del protector de pantalla activo",
		"Prévisualiser immédiatement l'économiseur d'écran actif",
		"Aktiven Bildschirmschoner sofort testen",
		"Anteprima immediata del salvaschermo attivo",
		"Visualizar imediatamente o protetor de tela ativo",
		"Pré-visualizar imediatamente a proteção de ecrã ativa",
		"Мгновенный предпросмотр активного режима заставки",
		"Natychmiastowy podgląd aktywnego wygaszacza ekranu",
		"Aktif ekran koruyucu modunu hemen önizleyin",
		"Bekijk direct een voorbeeld van de actieve screensaver",
		"Förhandsgranska det aktiva skärmsläckarläget direkt",
		"Forhåndsvis den aktive skjermsparermodusen umiddelbart",
		"Forhåndsvis den aktive pauseskærm med det samme",
		"Esikatsele aktiivinen näytönsäästäjä välittömästi",
		"Okamžitý náhled aktivního režimu spořiče obrazovky",
		"Az aktív képernyőkímélő azonnali előnézete",
		"Previzualizează imediat modul activ de screensaver",
		"Άμεση προεπισκόπηση της ενεργής προφύλαξης οθόνης",
		"現在のスクリーンセーバーを今すぐプレビュー表示します",
		"현재 설정된 화면 보호기를 즉시 미리 봅니다",
		"立即预览当前激活的屏幕保护程序模式",
		"立即預覽目前啟用的螢幕保護程式模式",
		"معاينة وضع شاشة التوقف النشط فوراً",
		"תצוגה מקדימה מיידית של שומר המסך הפעיל",
		"सक्रिय स्क्रीनसेवर मोड का तुरंत पूर्वावलोकन करें",
		"Pratinjau langsung mode screensaver aktif",
		"Xem trước ngay chế độ bảo vệ màn hình đang bật"
	}},
	{{
		"Trigger the marathon check overlay during your next playback",
		"Activar el aviso de maratón durante la próxima reproducción",
		"Déclencher l'invite lors de votre prochaine lecture",
		"Abfrage bei der nächsten Wiedergabe testen",
		"Attiva l'avviso durante la prossima riproduzione",
		"Ativar o aviso na próxima reprodução de vídeo",
		"Ativar o aviso na próxima reprodução de vídeo",
		"Показать окно проверки во время следующего воспроизведения",
		"Wywołaj monit podczas następnego odtwarzania wideo",
		"Sonraki oynatmada izleme kontrolünü tetikle",
		"Activeer de controle tijdens je volgende weergave",
		"Utlös kontrollen under din nästa uppspelning",
		"Utløs sjekken under neste avspilling",
		"Udløs kontrollen under din næste afspilning",
		"Näytä tarkistusikkuna seuraavan toiston aikana",
		"Spustit dotaz během příštího přehrávání videa",
		"Az ellenőrző ablak megjelenítése a következő lejátszáskor",
		"Declanșează verificarea în timpul următoarei redări",
		"Ενεργοποίηση ελέγχου στην επόμενη αναπαραγωγή",
		"次回の動画再生時に「まだ視聴中ですか？」画面をテスト表示",
		"다음 재생 시 '계속 시청하시겠습니까?' 알림을 테스트합니다",
		"在下次播放视频时触发“仍在观看？”确认弹窗",
		"在下次播放影片時觸發「仍在觀看？」確認彈窗",
		"تفعيل نافذة التحقق أثناء التشغيل القادم",
		"הפעל את בדיקת הצפייה בניגון הבא",
		"अगले प्लेबैक के दौरान 'अभी भी देख रहे हैं?' प्रॉम्प्ट दिखाएँ",
		"Picu dialog pemeriksaan saat pemutaran berikutnya",
		"Kích hoạt lời nhắc kiểm tra trong lần phát tiếp theo"
	}},
	{{
		"Deletes cached poster and backdrop textures to free space",
		"Elimina las texturas de pósters y fondos en caché para liberar espacio",
		"Supprime les affiches et fonds en cache pour libérer de l'espace",
		"Löscht zwischengespeicherte Poster und Hintergründe",
		"Elimina locandine e sfondi nella cache per liberare spazio",
		"Exclui pôsteres e fundos em cache para liberar espaço",
		"Elimina cartazes e fundos em cache para libertar espaço",
		"Удаляет кэшированные постеры и фоны для освобождения места",
		"Usuwa zapisane plakaty i tła, aby zwolnić miejsce",
		"Alan açmak için önbellekteki poster ve arka planları siler",
		"Verwijdert gecachte posters en achtergronden om ruimte vrij te maken",
		"Tar bort cachade affischer och bakgrunder för att frigöra utrymme",
		"Sletter bufrede plakater og bakgrunner for å frigjøre plass",
		"Sletter cachelagrede plakater og baggrunde for at frigøre plads",
		"Poistaa välimuistissa olevat julisteet ja taustat tilan vapauttamiseksi",
		"Smaže uložené plakáty a pozadí pro uvolnění místa",
		"Törli a gyorsítótárazott posztereket és háttereket",
		"Șterge posterele și fundalurile din cache pentru a elibera spațiu",
		"Διαγράφει αποθηκευμένες αφίσες και φόντα για εξοικονόμηση χώρου",
		"キャッシュされたポスターと背景画像を削除して空き容量を確保",
		"캐시된 포스터 및 배경 이미지를 삭제하여 공간을 확보합니다",
		"删除磁盘缓存的海报与背景纹理以释放存储空间",
		"刪除磁碟快取的海報與背景紋理以釋放儲存空間",
		"يحذف الملصقات والخلفيات المخزنة مؤقتاً لتوفير المساحة",
		"מוחק פוסטרים ורקעים מהמטמון לפינוי מקום",
		"स्थान खाली करने के लिए कैश किए गए पोस्टर और बैकड्रॉप हटाता है",
		"Menghapus cache poster dan latar belakang untuk melegakan ruang",
		"Xóa ảnh áp phích và hình nền lưu đệm để giải phóng dung lượng"
	}},
	{{
		"Current Stremio PS4 build",
		"Versión actual de Stremio PS4",
		"Version actuelle de Stremio PS4",
		"Aktuelle Stremio PS4-Version",
		"Versione attuale di Stremio PS4",
		"Compilação atual do Stremio PS4",
		"Compilação atual do Stremio PS4",
		"Текущая сборка Stremio PS4",
		"Aktualna wersja Stremio PS4",
		"Mevcut Stremio PS4 sürümü",
		"Huidige Stremio PS4-build",
		"Aktuell Stremio PS4-version",
		"Gjeldende Stremio PS4-versjon",
		"Nuværende Stremio PS4-version",
		"Nykyinen Stremio PS4 -versio",
		"Aktuální sestavení Stremio PS4",
		"Jelenlegi Stremio PS4 verzió",
		"Versiunea curentă Stremio PS4",
		"Τρέχουσα έκδοση Stremio PS4",
		"現在の Stremio PS4 ビルドバージョン",
		"현재 Stremio PS4 빌드 버전",
		"当前 Stremio PS4 构建版本",
		"目前 Stremio PS4 建置版本",
		"إصدار Stremio PS4 الحالي",
		"גרסת Stremio PS4 נוכחית",
		"वर्तमान Stremio PS4 बिल्ड",
		"Versi build Stremio PS4 saat ini",
		"Bản dựng Stremio PS4 hiện tại"
	}},
	{{
		"Hardware graphics and media pipeline",
		"Gráficos por hardware y motor multimedia",
		"Graphismes matériels et pipeline multimédia",
		"Hardware-Grafik und Medien-Pipeline",
		"Grafica hardware e pipeline multimediale",
		"Gráficos de hardware e pipeline de mídia",
		"Gráficos de hardware e pipeline multimédia",
		"Аппаратная графика и медиа-конвейер",
		"Grafika sprzętowa i potok multimedialny",
		"Donanım grafikleri ve medya hattı",
		"Hardwaregraphics en mediapijplijn",
		"Hårdvarugrafik och mediepipeline",
		"Maskinvaregrafikk og mediepipeline",
		"Hardwaregrafik og mediepipeline",
		"Laitteistografiikka ja mediaputki",
		"Hardwarová grafika a mediální pipeline",
		"Hardveres grafika és médiafolyamat",
		"Grafică hardware și pipeline media",
		"Υλικό γραφικών και πολυμέσων",
		"ハードウェアグラフィックスおよびメディアパイプライン",
		"하드웨어 그래픽 및 미디어 파이프라인",
		"硬件图形渲染与多媒体解码管线",
		"硬體圖形渲染與多媒體解碼管線",
		"معالج الرسوميات والوسائط",
		"צינור גרפיקה ומדיה בחומרה",
		"हार्डवेयर ग्राफ़िक्स और मीडिया पाइपलाइन",
		"Grafis perangkat keras dan pipeline media",
		"Đồ họa phần cứng và luồng xử lý đa phương tiện"
	}},
	// Common short tokens & values
	{{
		"Signed In", "Sesión iniciada", "Connecté", "Angemeldet", "Connesso",
		"Conectado", "Sessão iniciada", "Вход выполнен", "Zalogowano", "Giriş Yapıldı",
		"Ingelogd", "Inloggad", "Pålogget", "Logget ind", "Kirjautunut",
		"Přihlášen", "Bejelentkezve", "Conectat", "Συνδεδεμένος", "ログイン済み",
		"로그인됨", "已登录", "已登入", "تم تسجيل الدخول", "מחובר",
		"साइन इन", "Masuk", "Đã đăng nhập"
	}},
	{{
		"Autoplay On", "Autoplay Sí", "Lecture auto Oui", "Autoplay Ein", "Autoplay Sì",
		"Autoplay Ativo", "Autoplay Ativo", "Автовоспроизв. Вкл", "Autoodtw. Wł.", "Otomatik Açık",
		"Autoplay Aan", "Autoplay På", "Autospill På", "Autoplay Til", "Automaattitoisto Päällä",
		"Autopřehrávání Zap", "Autom. lejátszás Be", "Autoplay Pornit", "Αυτόματη Αναπ. Ναι", "自動再生 オン",
		"자동 재생 켜짐", "自动连播 开启", "自動連播 開啟", "تشغيل تلقائي مفعل", "ניגון אוטומטי פעיל",
		"ऑटोप्ले चालू", "Putar Otomatis Aktif", "Tự động phát Bật"
	}},
	{{
		"Autoplay Off", "Autoplay No", "Lecture auto Non", "Autoplay Aus", "Autoplay No",
		"Autoplay Inativo", "Autoplay Inativo", "Автовоспроизв. Выкл", "Autoodtw. Wył.", "Otomatik Kapalı",
		"Autoplay Uit", "Autoplay Av", "Autospill Av", "Autoplay Fra", "Automaattitoisto Pois",
		"Autopřehrávání Vyp", "Autom. lejátszás Ki", "Autoplay Oprit", "Αυτόματη Αναπ. Όχι", "自動再生 オフ",
		"자동 재생 꺼짐", "自动连播 关闭", "自動連播 關閉", "تشغيل تلقائي متوقف", "ניגון אוטומטי כבוי",
		"ऑटोप्ले बंद", "Putar Otomatis Nonaktif", "Tự động phát Tắt"
	}},
	{{
		"Idle Off", "Inactividad No", "Inactivité Non", "Inaktivität Aus", "Inattività No",
		"Inatividade Desl.", "Inatividade Desl.", "Ожидание Выкл", "Bezczynność Wył.", "Boşta Kapalı",
		"Inactiviteit Uit", "Inaktivitet Av", "Inaktivitet Av", "Inaktivitet Fra", "Valmiustila Pois",
		"Nečinnost Vyp", "Tétlenség Ki", "Inactivitate Oprit", "Αδράνεια Όχι", "待機タイマー オフ",
		"절전 대기 꺼짐", "待机屏保 关闭", "待機屏保 關閉", "الخمول متوقف", "המתנה כבויה",
		"निष्क्रियता बंद", "Diam Nonaktif", "Chờ Tắt"
	}},
	{{
		"Prompt Off", "Aviso No", "Invite Non", "Abfrage Aus", "Avviso No",
		"Aviso Desl.", "Aviso Desl.", "Проверка Выкл", "Pytanie Wył.", "İstem Kapalı",
		"Melding Uit", "Fråga Av", "Spørsmål Av", "Besked Fra", "Kysely Pois",
		"Dotaz Vyp", "Kérdés Ki", "Mesaj Oprit", "Ερώτηση Όχι", "確認表示 オフ",
		"시청 확인 꺼짐", "观看提示 关闭", "觀看提示 關閉", "التنبيه متوقف", "התראה כבויה",
		"प्रॉम्प्ट बंद", "Prompt Nonaktif", "Nhắc nhở Tắt"
	}},
	{{
		"Launch", "Iniciar", "Lancer", "Starten", "Avvia",
		"Iniciar", "Iniciar", "Запустить", "Uruchom", "Başlat",
		"Starten", "Starta", "Start", "Start", "Käynnistä",
		"Spustit", "Indítás", "Pornește", "Εκκίνηση", "起動",
		"실행", "启动", "啟動", "تشغيل", "הפעל",
		"शुरू करें", "Jalankan", "Khởi chạy"
	}},
	{{
		"Armed \xE2\x9C\x93", "Activado \xE2\x9C\x93", "Activé \xE2\x9C\x93", "Aktiviert \xE2\x9C\x93", "Attivato \xE2\x9C\x93",
		"Ativado \xE2\x9C\x93", "Ativado \xE2\x9C\x93", "Готово \xE2\x9C\x93", "Aktywne \xE2\x9C\x93", "Hazır \xE2\x9C\x93",
		"Actief \xE2\x9C\x93", "redo \xE2\x9C\x93", "Klar \xE2\x9C\x93", "Klar \xE2\x9C\x93", "Valmiina \xE2\x9C\x93",
		"Připraveno \xE2\x9C\x93", "Élesítve \xE2\x9C\x93", "Activat \xE2\x9C\x93", "Ενεργό \xE2\x9C\x93", "準備完了 \xE2\x9C\x93",
		"준비됨 \xE2\x9C\x93", "已就绪 \xE2\x9C\x93", "已就緒 \xE2\x9C\x93", "جاهز \xE2\x9C\x93", "מוכן \xE2\x9C\x93",
		"तैयार \xE2\x9C\x93", "Siap \xE2\x9C\x93", "Đã bật \xE2\x9C\x93"
	}},
	{{
		"Arm Test", "Preparar prueba", "Activer le test", "Test aktivieren", "Prepara test",
		"Ativar teste", "Ativar teste", "Включить тест", "Aktywuj test", "Testi Hazırla",
		"Test activeren", "Aktivera test", "Aktiver test", "Aktivér test", "Valmistele testi",
		"Aktivovat test", "Teszt élesítése", "Activează testul", "Ενεργοποίηση δοκιμής", "テスト予約",
		"테스트 예약", "启用测试", "啟用測試", "تفعيل الاختبار", "הכן בדיקה",
		"टेस्ट सक्रिय करें", "Aktifkan Tes", "Bật thử nghiệm"
	}},
	{{
		"Open Color Studio", "Abrir Estudio de Color", "Ouvrir le studio couleur", "Farbstudio öffnen", "Apri Studio Colore",
		"Abrir Estúdio de Cor", "Abrir Estúdio de Cor", "Открыть студию цвета", "Otwórz Studio Kolorów", "Renk Stüdyosunu Aç",
		"Open Kleurenstudio", "Öppna färgstudio", "Åpne fargestudio", "Åbn farvestudie", "Avaa väristudio",
		"Otevřít barevné studio", "Színstúdió megnyitása", "Deschide Studioul de Culori", "Άνοιγμα Στούντιο Χρωμάτων", "カラースタジオを開く",
		"컬러 스튜디오 열기", "打开调色工作室", "打開調色工作室", "فتح استوديو الألوان", "פתח סטודיו צבעים",
		"कलर स्टूडियो खोलें", "Buka Studio Warna", "Mở Xưởng Màu"
	}},
	{{
		"Custom Theme Studio", "Estudio de Temas Personalizados", "Studio de Thème Personnalisé", "Eigenes Design-Studio", "Studio Tema Personalizzato",
		"Estúdio de Tema Personalizado", "Estúdio de Tema Personalizado", "Студия пользовательских тем", "Studio Własnego Motywu", "Özel Tema Stüdyosu",
		"Aangepaste Themastudio", "Anpassad Temastudio", "Egendefinert Temastudio", "Brugerdefineret Temastudie", "Mukautettu teemastudio",
		"Studio vlastního motivu", "Egyéni Témastúdió", "Studio Temă Personalizată", "Στούντιο Προσαρμοσμένου Θέματος", "カスタムテーマスタジオ",
		"커스텀 테마 스튜디오", "自定义主题调色工作室", "自訂主題調色工作室", "استوديو السمات المخصصة", "סטודיו ערכות נושא",
		"कस्टम थीम स्टूडियो", "Studio Tema Kustom", "Xưởng Giao Diện Tùy Chỉnh"
	}},
	// Genres for Discover & Details
	{{
		"All Genres", "Todos los géneros", "Tous les genres", "Alle Genres", "Tutti i generi",
		"Todos os gêneros", "Todos os géneros", "Все жанры", "Wszystkie gatunki", "Tüm Türler",
		"Alle genres", "Alla genrer", "Alle sjangere", "Alle genrer", "Kaikki genret",
		"Všechny žánry", "Minden műfaj", "Toate genurile", "Όλα τα είδη", "すべてのジャンル",
		"모든 장르", "全部类型", "全部類型", "جميع الأنواع", "כל הז'אנרים",
		"सभी शैलियाँ", "Semua Genre", "Mọi thể loại"
	}},
	{{
		"Action", "Acción", "Action", "Action", "Azione",
		"Ação", "Ação", "Боевик", "Akcja", "Aksiyon",
		"Actie", "Action", "Action", "Action", "Toiminta",
		"Akční", "Akció", "Acțiune", "Δράση", "アクション",
		"액션", "动作", "動作", "أكشن", "פעולה",
		"एक्शन", "Aksi", "Hành động"
	}},
	{{
		"Adventure", "Aventura", "Aventure", "Abenteuer", "Avventura",
		"Aventura", "Aventura", "Приключения", "Przygodowy", "Macera",
		"Avontuur", "Äventyr", "Eventyr", "Eventyr", "Seikkailu",
		"Dobrodružný", "Kaland", "Aventură", "Περιπέτεια", "アドベンチャー",
		"모험", "冒险", "冒險", "مغامرة", "הרפתקאות",
		"साहसिक", "Petualangan", "Phiêu lưu"
	}},
	{{
		"Animation", "Animación", "Animation", "Animation", "Animazione",
		"Animação", "Animação", "Мультфильм", "Animacja", "Animasyon",
		"Animatie", "Animerat", "Animasjon", "Animation", "Animaatio",
		"Animovaný", "Animáció", "Animație", "Κινούμενα Σχέδια", "アニメーション",
		"애니메이션", "动画", "動畫", "رسوم متحركة", "אנימציה",
		"एनिमेशन", "Animasi", "Hoạt hình"
	}},
	{{
		"Comedy", "Comedia", "Comédie", "Komödie", "Commedia",
		"Comédia", "Comédia", "Комедия", "Komedia", "Komedi",
		"Komedie", "Komedi", "Komedie", "Komedie", "Komedia",
		"Komedie", "Vígjáték", "Comedie", "Κωμωδία", "コメディ",
		"코미디", "喜剧", "喜劇", "كوميديا", "קומדיה",
		"कॉमेडी", "Komedi", "Hài"
	}},
	{{
		"Crime", "Crimen", "Crime", "Krimi", "avventura/Crime",
		"Crime", "Crime", "Криминал", "Kryminał", "Suç",
		"Misdaad", "Kriminal", "Krim", "Krimi", "Rikos",
		"Krimi", "Bűnügyi", "Crimă", "Έγκλημα", "クライム",
		"범죄", "犯罪", "犯罪", "جريمة", "פשע",
		"अपराध", "Kriminal", "Hình sự"
	}},
	{{
		"Documentary", "Documental", "Documentaire", "Dokumentation", "Documentario",
		"Documentário", "Documentário", "Документальный", "Dokumentalny", "Belgesel",
		"Documentaire", "Dokumentär", "Dokumentar", "Dokumentar", "Dokumentti",
		"Dokumentární", "Dokumentum", "Documentar", "Ντοκιμαντέρ", "ドキュメンタリー",
		"다큐멘터리", "纪录片", "紀錄片", "وثائقي", "דוקומנטרי",
		"वृत्तचित्र", "Dokumenter", "Tài liệu"
	}},
	{{
		"Drama", "Drama", "Drame", "Drama", "Drammatico",
		"Drama", "Drama", "Драма", "Dramat", "Dram",
		"Drama", "Drama", "Drama", "Drama", "Draama",
		"Drama", "Dráma", "Dramă", "Δράμα", "ドラマ",
		"드라마", "剧情", "劇情", "دراما", "דרמה",
		"ड्रामा", "Drama", "Chính kịch"
	}},
	{{
		"Family", "Familia", "Famille", "Familie", "Famiglia",
		"Família", "Família", "Семейный", "Familijny", "Aile",
		"Familie", "Familj", "Familie", "Familie", "Perhe",
		"Rodinný", "Családi", "Familie", "Οικογενειακό", "ファミリー",
		"가족", "家庭", "家庭", "عائلي", "משפחה",
		"पारिवारिक", "Keluarga", "Gia đình"
	}},
	{{
		"Fantasy", "Fantasía", "Fantastique", "Fantasy", "Fantasy",
		"Fantasia", "Fantasia", "Фэнтези", "Fantasy", "Fantastik",
		"Fantasy", "Fantasy", "Fantasy", "Fantasy", "Fantasia",
		"Fantasy", "Fantasy", "Fantezie", "Φαντασία", "ファンタジー",
		"판타지", "奇幻", "奇幻", "خيال", "פנטזיה",
		"फ़ैंटेसी", "Fantasi", "Giả tưởng"
	}},
	{{
		"Horror", "Terror", "Horreur", "Horror", "Horror",
		"Terror", "Terror", "Ужасы", "Horror", "Korku",
		"Horror", "Skräck", "Skrekk", "Gyser", "Kauhu",
		"Horor", "Horror", "Horror", "Τρόμου", "ホラー",
		"공포", "恐怖", "恐怖", "رعب", "אימה",
		"हॉरर", "Horor", "Kinh dị"
	}},
	{{
		"Mystery", "Misterio", "Mystère", "Mystery", "Mistero",
		"Mistério", "Mistério", "Детектив", "Tajemnica", "Gizem",
		"Mysterie", "Mysterium", "Mysterium", "Mysterium", "Mysteeri",
		"Mysteriózní", "Rejtély", "Mister", "Μυστήριο", "ミステリー",
		"미스터리", "悬疑", "懸疑", "غموض", "מסתורין",
		"रहस्य", "Misteri", "Bí ẩn"
	}},
	{{
		"Romance", "Romance", "Romance", "Romantik", "Romantico",
		"Romance", "Romance", "Мелодрама", "Romans", "Romantik",
		"Romantiek", "Romantik", "Romantikk", "Romantik", "Romantiikka",
		"Romantický", "Romantikus", "Romantic", "Ρομαντικό", "ロマンス",
		"로맨스", "爱情", "愛情", "رومانسي", "רומנטיקה",
		"रोमांस", "Romansa", "Lãng mạn"
	}},
	{{
		"Sci-Fi", "Ciencia ficción", "Science-Fiction", "Sci-Fi", "Fantascienza",
		"Ficção Científica", "Ficção Científica", "Фантастика", "Sci-Fi", "Bilim Kurgu",
		"Sci-Fi", "Sci-Fi", "Sci-Fi", "Sci-Fi", "Scifi",
		"Sci-Fi", "Sci-Fi", "SF", "Επιστημονική Φαντασία", "SF",
		"SF", "科幻", "科幻", "خيال علمي", "מדע בדיוני",
		"साइंस-फ़ाई", "Fiksi Ilmiah", "Khoa học viễn tưởng"
	}},
	{{
		"Thriller", "Suspense", "Thriller", "Thriller", "Thriller",
		"Suspense", "Thriller", "Триллер", "Thriller", "Gerilim",
		"Thriller", "Thriller", "Thriller", "Thriller", "Trilleri",
		"Thriller", "Thriller", "Thriller", "Θρίλερ", "スリラー",
		"스릴러", "惊悚", "驚悚", "إثارة", "מתח",
		"थ्रिलर", "Thriller", "Giật gân"
	}},
	// Controller Hint Actions
	{{
		"Navigate", "Navegar", "Naviguer", "Navigieren", "Naviga",
		"Navegar", "Navegar", "Навигация", "Nawiguj", "Gezin",
		"Navigeren", "Navigera", "Naviger", "Naviger", "Selaa",
		"Navigovat", "Navigálás", "Navighează", "Πλοήγηση", "移動",
		"이동", "导航", "導航", "تنقل", "ניווט",
		"नेविगेट", "Navigasi", "Di chuyển"
	}},
	{{
		"Adjust", "Ajustar", "Ajuster", "Anpassen", "Regola",
		"Ajustar", "Ajustar", "Изменить", "Dostosuj", "Ayarla",
		"Aanpassen", "Justera", "Juster", "Juster", "Säädä",
		"Upravit", "Beállítás", "Ajustează", "Ρύθμιση", "調整",
		"조절", "调节", "調節", "ضبط", "כוונן",
		"समायोजित करें", "Sesuaikan", "Điều chỉnh"
	}},
	{{
		"Fast Step", "Paso rápido", "Pas rapide", "Schnellschritt", "Passo rapido",
		"Passo rápido", "Passo rápido", "Быстрый шаг", "Szybki krok", "Hızlı Adım",
		"Snelle stap", "Snabbsteg", "Raskt steg", "Hurtigt trin", "Nopea askel",
		"Rychlý krok", "Gyors léptetés", "Pas rapid", "Γρήγορο βήμα", "高速変更",
		"빠른 이동", "快速调节", "快速調節", "خطوة سريعة", "צעד מהיר",
		"तेज़ बदलाव", "Langkah Cepat", "Tua nhanh"
	}},
	{{
		"Select Category", "Elegir categoría", "Choisir catégorie", "Kategorie wählen", "Scegli categoria",
		"Selecionar categoria", "Selecionar categoria", "Выбрать категорию", "Wybierz kategorię", "Kategori Seç",
		"Categorie kiezen", "Välj kategori", "Velg kategori", "Vælg kategori", "Valitse kategoria",
		"Vybrat kategorii", "Kategória választása", "Selectează categoria", "Επιλογή κατηγορίας", "カテゴリー選択",
		"카테고리 선택", "选择分类", "選擇分類", "اختر الفئة", "בחר קטגוריה",
		"श्रेणी चुनें", "Pilih Kategori", "Chọn danh mục"
	}},
	{{
		"Open Submenu", "Abrir submenú", "Ouvrir sous-menu", "Untermenü öffnen", "Apri sottomenu",
		"Abrir submenu", "Abrir submenu", "Открыть подменю", "Otwórz podmenu", "Alt Menüyü Aç",
		"Submenu openen", "Öppna undermeny", "Åpne undermeny", "Åbn undermenu", "Avaa alavalikko",
		"Otevřít podnabídku", "Almenü megnyitása", "Deschide submeniul", "Άνοιγμα υπομενού", "サブメニューを開く",
		"하위 메뉴 열기", "打开子菜单", "打開子選單", "فتح القائمة الفرعية", "פתח תת-תפריט",
		"सबमेनू खोलें", "Buka Submenu", "Mở menu phụ"
	}},
	{{
		"Quick Language", "Idioma rápido", "Langue rapide", "Schnellsprache", "Lingua rapida",
		"Idioma rápido", "Idioma rápido", "Быстрый язык", "Szybki język", "Hızlı Dil",
		"Snelle taal", "Snabbspråk", "Hurtigspråk", "Hurtigt sprog", "Pikakieli",
		"Rychlý jazyk", "Gyors nyelvváltás", "Limbă rapidă", "Γρήγορη γλώσσα", "言語クイック切替",
		"빠른 언어 변경", "快速切换语言", "快速切換語言", "تغيير اللغة سريعاً", "שפה מהירה",
		"त्वरित भाषा", "Bahasa Cepat", "Đổi ngôn ngữ nhanh"
	}},
	{{
		"Select Option", "Elegir opción", "Choisir option", "Option wählen", "Scegli opzione",
		"Selecionar opção", "Selecionar opção", "Выбрать опцию", "Wybierz opcję", "Seçenek Seç",
		"Optie kiezen", "Välj alternativ", "Velg alternativ", "Vælg indstilling", "Valitse vaihtoehto",
		"Vybrat možnost", "Opció választása", "Selectează opțiunea", "Επιλογή ρύθμισης", "項目を選択",
		"옵션 선택", "选择选项", "選擇選項", "اختر الخيار", "בחר אפשרות",
		"विकल्प चुनें", "Pilih Opsi", "Chọn tùy chọn"
	}},
	{{
		"Change Value", "Cambiar valor", "Modifier valeur", "Wert ändern", "Cambia valore",
		"Alterar valor", "Alterar valor", "Изменить значение", "Zmień wartość", "Değeri Değiştir",
		"Waarde wijzigen", "Ändra värde", "Endre verdi", "Skift værdi", "Muuta arvoa",
		"Změnit hodnotu", "Érték módosítása", "Schimbă valoarea", "Αλλαγή τιμής", "値を変更",
		"값 변경", "修改数值", "修改數值", "تغيير القيمة", "שנה ערך",
		"मान बदलें", "Ubah Nilai", "Đổi giá trị"
	}},
	{{
		"Activate", "Activar", "Activer", "Aktivieren", "Attiva",
		"Ativar", "Ativar", "Активировать", "Aktywuj", "Etkinleştir",
		"Activeren", "Aktivera", "Aktiver", "Aktivér", "Aktivoi",
		"Aktivovat", "Aktiválás", "Activează", "Ενεργοποίηση", "決定",
		"실행", "确认执行", "確認執行", "تفعيل", "הפעל",
		"सक्रिय करें", "Aktifkan", "Kích hoạt"
	}},
	{{
		"Row", "Fila", "Rangée", "Reihe", "Riga",
		"Fileira", "Linha", "Ряд", "Rząd", "Satır",
		"Rij", "Rad", "Rad", "Række", "Rivi",
		"Řádek", "Sor", "Rând", "Σειρά", "行移動",
		"행 이동", "切换行", "切換列", "صف", "שורה",
		"पंक्ति", "Baris", "Hàng"
	}},
	{{
		"Scroll Row", "Desplazar fila", "Faire défiler", "Reihe scrollen", "Scorri riga",
		"Rolar fileira", "Deslocar linha", "Прокрутка ряда", "Przewiń rząd", "Satırı Kaydır",
		"Rij scrollen", "Bläddra rad", "Bla i rad", "Rul række", "Vieritä riviä",
		"Posunout řádek", "Sor görgetése", "Derulează rândul", "Κύλιση σειράς", "横スクロール",
		"가로 스크롤", "左右滚动", "左右捲動", "تمرير الصف", "גלול שורה",
		"पंक्ति स्क्रॉल करें", "Gulir Baris", "Cuộn hàng"
	}},
	{{
		"View Filmography", "Ver filmografía", "Voir filmographie", "Filmografie ansehen", "Vedi filmografia",
		"Ver filmografia", "Ver filmografia", "Фильмография", "Zobacz filmografię", "Filmografiyi Gör",
		"Bekijk filmografie", "Visa filmografi", "Se filmografi", "Se filmografi", "Näytä filmografia",
		"Zobrazit filmografii", "Filmográfia megtekintése", "Vezi filmografia", "Προβολή φιλμογραφίας", "出演作品を見る",
		"필모그래피 보기", "查看作品集", "查看作品集", "عرض الأعمال", "צפה בפילמוגרפיה",
		"फ़िल्मोग्राफ़ी देखें", "Lihat Filmografi", "Xem danh sách phim"
	}},
	{{
		"Open Title", "Abrir título", "Ouvrir le titre", "Titel öffnen", "Apri titolo",
		"Abrir título", "Abrir título", "Открыть", "Otwórz tytuł", "İçeriği Aç",
		"Titel openen", "Öppna titel", "Åpne tittel", "Åbn titel", "Avaa nimike",
		"Otevřít titul", "Cím megnyitása", "Deschide titlul", "Άνοιγμα τίτλου", "作品を開く",
		"작품 열기", "打开详情", "打開詳情", "فتح العمل", "פתח כותר",
		"शीर्षक खोलें", "Buka Judul", "Mở phim"
	}},
	// Addons screen tabs & badges
	{{
		"Installed", "Instalados", "Installés", "Installiert", "Installati",
		"Instalados", "Instalados", "Установленные", "Zainstalowane", "Yüklü",
		"Geïnstalleerd", "Installerade", "Installert", "Installeret", "Asennetut",
		"Nainstalované", "Telepített", "Instalate", "Εγκατεστημένα", "インストール済み",
		"설치됨", "已安装", "已安裝", "المثبتة", "מותקנים",
		"इंस्टॉल किए गए", "Terpasang", "Đã cài đặt"
	}},
	{{
		"Official", "Oficiales", "Officiels", "Offiziell", "Ufficiali",
		"Oficiais", "Oficiais", "Официальные", "Oficjalne", "Resmi",
		"Officieel", "Officiella", "Offisielle", "Officielle", "Viralliset",
		"Oficiální", "Hivatalos", "Oficiale", "Επίσημα", "公式",
		"공식", "官方插件", "官方外掛", "رسمية", "רשמיים",
		"आधिकारिक", "Resmi", "Chính thức"
	}},
	{{
		"Community", "Comunidad", "Communauté", "Community", "Comunità",
		"Comunidade", "Comunidade", "Сообщество", "Społeczność", "Topluluk",
		"Community", "Community", "Fellesskap", "Fællesskab", "Yhteisö",
		"Komunitní", "Közösségi", "Comunitate", "Κοινότητα", "コミュニティ",
		"커뮤니티", "社区插件", "社群外掛", "المجتمع", "קהילה",
		"कम्युनिटी", "Komunitas", "Cộng đồng"
	}},
	{{
		"Catalogs", "Catálogos", "Catalogues", "Kataloge", "Cataloghi",
		"Catálogos", "Catálogos", "Каталоги", "Katalogi", "Kataloglar",
		"Catalogi", "Kataloger", "Kataloger", "Kataloger", "Luettelot",
		"Katalogy", "Katalógusok", "Cataloage", "Κατάλογοι", "カタログ",
		"카탈로그", "目录列表", "目錄列表", "الكتالوجات", "קטלוגים",
		"कैटलॉग", "Katalog", "Danh mục"
	}},
	{{
		"Metadata", "Metadatos", "Métadonnées", "Metadaten", "Metadati",
		"Metadados", "Metadados", "Метаданные", "Metadane", "Meta Veriler",
		"Metadata", "Metadata", "Metadata", "Metadata", "Metatiedot",
		"Metadata", "Metaadatok", "Metadate", "Μεταδεδομένα", "メタデータ",
		"메타데이터", "元数据", "元數據", "البيانات الوصفية", "מטא-נתונים",
		"मेटाडेटा", "Metadata", "Siêu dữ liệu"
	}},
	{{
		"Calendar", "Calendario", "Calendrier", "Kalender", "Calendario",
		"Calendário", "Calendário", "Календарь", "Kalendarz", "Takvim",
		"Kalender", "Kalender", "Kalender", "Kalender", "Kalenteri",
		"Kalendář", "Naptár", "Calendar", "Ημερολόγιο", "カレンダー",
		"캘린더", "剧集日历", "劇集日曆", "التقويم", "לוח שנה",
		"कैलेंडर", "Kalender", "Lịch phát sóng"
	}},
	{{
		"Calendar \xC2\xB7 Upcoming & Recent Episodes", "Calendario \xC2\xB7 Próximos y recientes episodios", "Calendrier \xC2\xB7 Épisodes à venir et récents", "Kalender \xC2\xB7 Kommende & neue Folgen", "Calendario \xC2\xB7 Prossimi e nuovi episodi",
		"Calendário \xC2\xB7 Próximos e novos episódios", "Calendário \xC2\xB7 Próximos e novos episódios", "Календарь \xC2\xB7 Новые и будущие серии", "Kalendarz \xC2\xB7 Nadchodzące i nowe odcinki", "Takvim \xC2\xB7 Yaklaşan ve Yeni Bölümler",
		"Kalender \xC2\xB7 Binnenkort & nieuwe afleveringen", "Kalender \xC2\xB7 Kommande och nya avsnitt", "Kalender \xC2\xB7 Kommende og nye episoder", "Kalender \xC2\xB7 Kommende og nye afsnit", "Kalenteri \xC2\xB7 Tulevat ja uudet jaksot",
		"Kalendář \xC2\xB7 Nadcházející a nové díly", "Naptár \xC2\xB7 Közelgő és új epizódok", "Calendar \xC2\xB7 Episoade viitoare și recente", "Ημερολόγιο \xC2\xB7 Επόμενα και νέα επεισόδια", "カレンダー \xC2\xB7 今後のエピソードと最新話",
		"캘린더 \xC2\xB7 예정 및 최신 에피소드", "剧集日历 \xC2\xB7 即将播出与最新剧集", "劇集日曆 \xC2\xB7 即將播出與最新劇集", "التقويم \xC2\xB7 الحلقات القادمة والحديثة", "לוח שנה \xC2\xB7 פרקים קרובים וחדשים",
		"कैलेंडर \xC2\xB7 आगामी और नए एपिसोड", "Kalender \xC2\xB7 Episode Mendatang & Terbaru", "Lịch \xC2\xB7 Tập sắp chiếu & mới nhất"
	}},
	{{
		"Skip Intro", "Saltar intro", "Passer l'intro", "Intro überspringen", "Salta intro",
		"Pular abertura", "Saltar intro", "Пропустить заставку", "Pomiń intro", "İntroyu Atla",
		"Intro overslaan", "Hoppa över intro", "Hopp over intro", "Spring intro over", "Ohita intro",
		"Přeskočit úvod", "Főcím átugrása", "Sari peste intro", "Παράλειψη εισαγωγής", "イントロをスキップ",
		"인트로 건너뛰기", "跳过片头", "跳過片頭", "تخطي المقدمة", "דלג על פתיח",
		"इंट्रो स्किप करें", "Lewati Intro", "Bỏ qua mở đầu"
	}},
	{{
		"Playback Speed", "Velocidad de reproducción", "Vitesse de lecture", "Wiedergabegeschwindigkeit", "Velocità di riproduzione",
		"Velocidade de reprodução", "Velocidade de reprodução", "Скорость воспроизведения", "Prędkość odtwarzania", "Oynatma Hızı",
		"Afspeelsnelheid", "Uppspelningshastighet", "Avspillingshastighet", "Afspilningshastighed", "Toistonopeus",
		"Rychlost přehrávání", "Lejátszási sebesség", "Viteză de redare", "Ταχύτητα αναπαραγωγής", "再生速度",
		"재생 속도", "播放速度", "播放速度", "سرعة التشغيل", "מהירות ניגון",
		"प्लेबैक गति", "Kecepatan Pemutaran", "Tốc độ phát"
	}},
	{{
		"Subtitle background opacity", "Opacidad del fondo de subtítulos", "Opacité du fond des sous-titres", "Untertitel-Hintergrunddeckkraft", "Opacità sfondo sottotitoli",
		"Opacidade do fundo da legenda", "Opacidade do fundo das legendas", "Прозрачность фона субтитров", "Przezroczystość tła napisów", "Altyazı arka plan opaklığı",
		"Ondertitel achtergronddekking", "Bakgrundsopacitet för undertexter", "Bakgrunnsdekkevne for undertekst", "Baggrundsopacitet for undertekster", "Tekstityksen taustan peittävyys",
		"Neprůhlednost pozadí titulků", "Felirat hátterének átlátszatlansága", "Opacitatea fundalului subtitrării", "Αδιαφάνεια φόντου υποτίτλων", "字幕背景の不透明度",
		"자막 배경 불투명도", "字幕背景不透明度", "字幕背景不透明度", "شفافية خلفية الترجمة", "אטימות רקע כתוביות",
		"उपशीर्षक पृष्ठभूमि अपारदर्शिता", "Opasitas latar teks", "Độ mờ nền phụ đề"
	}},
	{{
		"Subtitle vertical position", "Posición vertical de subtítulos", "Position verticale des sous-titres", "Vertikale Untertitelposition", "Posizione verticale sottotitoli",
		"Posição vertical da legenda", "Posição vertical das legendas", "Вертикальная позиция субтитров", "Pionowa pozycja napisów", "Altyazı dikey konumu",
		"Verticale positie ondertitels", "Vertikal position för undertexter", "Vertikal posisjon for undertekst", "Vertikal placering af undertekster", "Tekstityksen pystysijainti",
		"Svislá poloha titulků", "Felirat függőleges pozíciója", "Poziția verticală a subtitrării", "Κάθετη θέση υποτίτλων", "字幕の垂直位置",
		"자막 수직 위치", "字幕垂直位置", "字幕垂直位置", "الموضع الرأسي للترجمة", "מיקום אנכי של כתוביות",
		"उपशीर्षक लंबवत स्थिति", "Posisi vertikal teks", "Vị trí dọc của phụ đề"
	}},
	{{
		"Mark Watched", "Marcar visto", "Marquer vu", "Als gesehen", "Segna visto",
		"Marcar assistido", "Marcar visto", "Отметить просмотренным", "Oznacz jako obejrzane", "İzlendi İşaretle",
		"Markeer bekeken", "Markera sedd", "Merk som sett", "Markér som set", "Merkitse katsotuksi",
		"Označit jako zhlédnuté", "Megtekintettnek jelöl", "Marchează vizionat", "Σήμανση ως ειδωμένο", "視聴済みにする",
		"시청함으로 표시", "标记为已看", "標記為已看", "تحديد كمشاهد", "סמן כנצפה",
		"देखा गया चिह्नित करें", "Tandai Sudah Ditonton", "Đánh dấu đã xem"
	}},
	{{
		"Mark as Watched", "Marcar como visto", "Marquer comme vu", "Als gesehen markieren", "Segna come già visto",
		"Marcar como assistido", "Marcar como visto", "Отметить как просмотренное", "Oznacz jako obejrzane", "İzlendi Olarak İşaretle",
		"Markeer als bekeken", "Markera som sedd", "Merk som sett", "Markér som set", "Merkitse katsotuksi",
		"Označit jako zhlédnuté", "Megjelölés megtekintettként", "Marchează ca vizionat", "Σήμανση ως ειδωμένο", "視聴済みにマーク",
		"시청함으로 표시", "标记为已观看", "標記為已觀看", "تحديد كمشاهد", "סמן כנצפה",
		"देखा गया चिह्नित करें", "Tandai Sudah Ditonton", "Đánh dấu là đã xem"
	}},
	{{
		"Mark as Unwatched", "Marcar como no visto", "Marquer comme non vu", "Als ungesehen markieren", "Segna come non visto",
		"Marcar como não assistido", "Marcar como não visto", "Отметить как непросмотренное", "Oznacz jako nieobejrzane", "İzlenmedi Olarak İşaretle",
		"Markeer als onbekeken", "Markera som osedd", "Merk som usett", "Markér som ikke set", "Merkitse katsomattomaksi",
		"Označit jako nezhlédnuté", "Megjelölés nem megtekintettként", "Marchează ca nevizionat", "Σήμανση ως μη ειδωμένο", "未視聴にマーク",
		"미시청으로 표시", "标记为未观看", "標記為未觀看", "تحديد كغير مشاهد", "סמן כלא נצפה",
		"अनदेखा चिह्नित करें", "Tandai Belum Ditonton", "Đánh dấu là chưa xem"
	}},
	{{
		"Mark Watched / Unwatched", "Marcar visto / no visto", "Marquer vu / non vu", "Gesehen / Ungesehen", "Segna visto / non visto",
		"Marcar assistido / não assistido", "Marcar visto / não visto", "Просмотрено / Не просмотрено", "Obejrzane / Nieobejrzane", "İzlendi / İzlenmedi",
		"Bekeken / Onbekeken", "Sedd / Osedd", "Sett / Usett", "Set / Ikke set", "Katsottu / Katsomaton",
		"Zhlédnuto / Nezhlédnuto", "Megtekintett / Nem megtekintett", "Vizionat / Nevizionat", "Ειδωμένο / Μη ειδωμένο", "視聴済み / 未視聴",
		"시청함 / 미시청", "标记已看 / 未看", "標記已看 / 未看", "مشاهد / غير مشاهد", "נצפה / לא נצפה",
		"देखा / अनदेखा", "Sudah / Belum Ditonton", "Đã xem / Chưa xem"
	}},
	{{
		"Watched", "Visto", "Vu", "Gesehen", "Visto",
		"Assistido", "Visto", "Просмотрено", "Obejrzane", "İzlendi",
		"Bekeken", "Sedd", "Sett", "Set", "Katsottu",
		"Zhlédnuto", "Megtekintve", "Vizionat", "Ειδωμένο", "視聴済み",
		"시청함", "已观看", "已觀看", "تمت المشاهدة", "נצפה",
		"देखा गया", "Sudah Ditonton", "Đã xem"
	}},
	{{
		"Live TV", "TV en vivo", "TV en direct", "Live-TV", "TV in diretta",
		"TV ao vivo", "TV em direto", "Прямой эфир ТВ", "Telewizja na żywo", "Canlı TV",
		"Live-tv", "Live-TV", "Direkte-TV", "Live-TV", "Live-TV",
		"Živé TV", "Élő TV", "TV în direct", "Ζωντανή τηλεόραση", "ライブTV",
		"라이브 TV", "电视直播", "電視直播", "بث تلفزيوني مباشر", "טלוויזיה בשידור חי",
		"लाइव टीवी", "TV Langsung", "Truyền hình trực tiếp"
	}},
	{{
		"Channels", "Canales", "Chaînes", "Kanäle", "Canali",
		"Canais", "Canais", "Каналы", "Kanały", "Kanallar",
		"Kanalen", "Kanaler", "Kanaler", "Kanaler", "Kanavat",
		"Kanály", "Csatornák", "Canale", "Κανάλια", "チャンネル",
		"채널", "频道", "頻道", "القنوات", "ערוצים",
		"चैनल", "Saluran", "Kênh"
	}},
	{{
		"Guest / Anonymous", "Invitado / Anónimo", "Invité / Anonyme", "Gast / Anonym", "Ospite / Anonimo",
		"Convidado / Anônimo", "Convidado / Anónimo", "Гость / Аноним", "Gość / Anonimowy", "Misafir / Anonim",
		"Gast / Anoniem", "Gäst / Anonym", "Gjest / Anonym", "Gæst / Anonym", "Vieras / Anonyymi",
		"Host / Anonymní", "Vendég / Névtelen", "Oaspete / Anonim", "Επισκέπτης / Ανώνυμος", "ゲスト / 匿名",
		"게스트 / 익명", "访客 / 匿名", "訪客 / 匿名", "ضيف / مجهول", "אורח / אנונימי",
		"अतिथि / अज्ञात", "Tamu / Anonim", "Khách / Ẩn danh"
	}},
	{{
		"Default stream quality", "Calidad de transmisión predeterminada", "Qualité de flux par défaut", "Standard-Streamqualität", "Qualità stream predefinita",
		"Qualidade de transmissão padrão", "Qualidade de stream predefinida", "Качество потока по умолчанию", "Domyślna jakość strumienia", "Varsayılan yayın kalitesi",
		"Standaard streamkwaliteit", "Standardströmkvalitet", "Standard strømmekvalitet", "Standard streamkvalitet", "Oletusstriimauslaatu",
		"Výchozí kvalita streamu", "Alapértelmezett streamminőség", "Calitate flux implicită", "Προεπιλεγμένη ποιότητα ροής", "標準ストリーム画質",
		"기본 스트림 화질", "默认流媒体画质", "預設串流畫質", "جودة البث الافتراضية", "איכות הזרמה ברירת מחדל",
		"डिफ़ॉल्ट स्ट्रीम गुणवत्ता", "Kualitas streaming default", "Chất lượng luồng mặc định"
	}},
	{{
		"Cache Cleared \xE2\x9C\x93", "Caché borrada \xE2\x9C\x93", "Cache vidé \xE2\x9C\x93", "Cache geleert \xE2\x9C\x93", "Cache svuotata \xE2\x9C\x93",
		"Cache limpo \xE2\x9C\x93", "Cache limpa \xE2\x9C\x93", "Кэш очищен \xE2\x9C\x93", "Wyczyszczono \xE2\x9C\x93", "Önbellek Temizlendi \xE2\x9C\x93",
		"Cache gewist \xE2\x9C\x93", "Cache rensad \xE2\x9C\x93", "Hurtigbuffer tømt \xE2\x9C\x93", "Cache ryddet \xE2\x9C\x93", "Välimuisti tyhjennetty \xE2\x9C\x93",
		"Mezipaměť vymazána \xE2\x9C\x93", "Gyorsítótár törölve \xE2\x9C\x93", "Cache golit \xE2\x9C\x93", "Η μνήμη εκκαθαρίστηκε \xE2\x9C\x93", "キャッシュ削除完了 \xE2\x9C\x93",
		"캐시 삭제 완료 \xE2\x9C\x93", "缓存已清理 \xE2\x9C\x93", "快取已清理 \xE2\x9C\x93", "تم مسح التخزين المؤقت \xE2\x9C\x93", "המטמון נוקה \xE2\x9C\x93",
		"कैश साफ़ हो गया \xE2\x9C\x93", "Cache Dihapus \xE2\x9C\x93", "Đã xóa bộ nhớ đệm \xE2\x9C\x93"
	}},
	{{
		"Application version", "Versión de la aplicación", "Version de l'application", "Anwendungsversion", "Versione dell'applicazione",
		"Versão do aplicativo", "Versão da aplicação", "Версия приложения", "Wersja aplikacji", "Uygulama sürümü",
		"Applicatieversie", "Programversion", "Applikasjonsversjon", "Programversion", "Sovelluksen versio",
		"Verze aplikace", "Alkalmazás verziója", "Versiunea aplicației", "Έκδοση εφαρμογής", "アプリケーションのバージョン",
		"애플리케이션 버전", "应用程序版本", "應用程式版本", "إصدار التطبيق", "גרסת האפליקציה",
		"एप्लिकेशन संस्करण", "Versi aplikasi", "Phiên bản ứng dụng"
	}},
	{{
		"Auto (Best)", "Auto (Mejor)", "Auto (Meilleure)", "Auto (Beste)", "Auto (Migliore)",
		"Auto (Melhor)", "Auto (Melhor)", "Авто (Лучшее)", "Auto (Najlepsza)", "Otomatik (En İyi)",
		"Auto (Beste)", "Auto (Bästa)", "Auto (Beste)", "Auto (Bedste)", "Auto (Paras)",
		"Auto (Nejlepší)", "Auto (Legjobb)", "Auto (Cea mai bună)", "Αυτόματο (Καλύτερο)", "自動 (最高画質)",
		"자동 (최고 화질)", "自动 (最佳)", "自動 (最佳)", "تلقائي (الأفضل)", "אוטומטי (הכי טוב)",
		"ऑटो (सर्वश्रेष्ठ)", "Otomatis (Terbaik)", "Tự động (Tốt nhất)"
	}},
	{{
		"Auto / Best", "Auto / Mejor", "Auto / Meilleure", "Auto / Beste", "Auto / Migliore",
		"Auto / Melhor", "Auto / Melhor", "Авто / Лучшее", "Auto / Najlepsza", "Otomatik / En İyi",
		"Auto / Beste", "Auto / Bästa", "Auto / Beste", "Auto / Bedste", "Auto / Paras",
		"Auto / Nejlepší", "Auto / Legjobb", "Auto / Optim", "Αυτόματο / Καλύτερο", "自動 / 最高画質",
		"자동 / 최고 화질", "自动 / 最佳", "自動 / 最佳", "تلقائي / الأفضل", "אוטומטי / הכי טוב",
		"ऑटो / सर्वश्रेष्ठ", "Otomatis / Terbaik", "Tự động / Tốt nhất"
	}},
	{{
		"Always Ask", "Preguntar siempre", "Toujours demander", "Immer fragen", "Chiedi sempre",
		"Sempre perguntar", "Perguntar sempre", "Всегда спрашивать", "Zawsze pytaj", "Her Zaman Sor",
		"Altijd vragen", "Fråga alltid", "Spør alltid", "Spørg altid", "Kysy aina",
		"Vždy se zeptat", "Mindig kérdezzen", "Întreabă mereu", "Πάντα ερώτηση", "毎回確認する",
		"항상 묻기", "每次询问", "每次詢問", "اسأل دائماً", "שאל תמיד",
		"हमेशा पूछें", "Selalu Tanya", "Luôn hỏi"
	}},
	{{
		"Auto Resume", "Reanudar automáticamente", "Reprise automatique", "Automatisch fortsetzen", "Riprendi automaticamente",
		"Retomar automaticamente", "Retomar automaticamente", "Автопродолжение", "Wznawiaj automatycznie", "Otomatik Devam Et",
		"Automatisch hervatten", "Återuppta automatiskt", "Fortsett automatisk", "Genoptag automatisk", "Jatka automaattisesti",
		"Automaticky pokračovat", "Automatikus folytatás", "Reluare automată", "Αυτόματη συνέχιση", "自動的に続きから再生",
		"자동 이어보기", "自动续播", "自動續播", "استئناف تلقائي", "המשך אוטומטית",
		"ऑटो रीज़्यूम", "Lanjutkan Otomatis", "Tự động phát tiếp"
	}},
	{{
		"Start Over", "Empezar de nuevo", "Recommencer", "Von vorn beginnen", "Ricomincia da capo",
		"Começar do início", "Recomeçar do início", "Начать сначала", "Zacznij od nowa", "Baştan Başla",
		"Opnieuw beginnen", "Börja om", "Start på nytt", "Start forfra", "Aloita alusta",
		"Začít znovu", "Újrakezdés", "De la început", "Από την αρχή", "最初から再生",
		"처음부터 재생", "从头开始", "從頭開始", "البدء من جديد", "התחל מחדש",
		"शुरू से चलाएँ", "Mulai dari Awal", "Phát lại từ đầu"
	}},
	{{
		"Extra Large", "Extra grande", "Très grand", "Extra groß", "Molto grande",
		"Extra grande", "Extra grande", "Очень крупный", "Bardzo duży", "Çok Büyük",
		"Extra groot", "Extra stor", "Ekstra stor", "Ekstra stor", "Erittäin suuri",
		"Extra velké", "Extra nagy", "Foarte mare", "Πολύ μεγάλο", "特大",
		"매우 크게", "特大", "特大", "كبير جداً", "גדול במיוחד",
		"बहुत बड़ा", "Sangat Besar", "Cực lớn"
	}},
	{{
		"minutes", "minutos", "minutes", "Minuten", "minuti",
		"minutos", "minutos", "мин.", "min", "dakika",
		"minuten", "minuter", "minutter", "minutter", "minuuttia",
		"minut", "perc", "minute", "λεπτά", "分",
		"분", "分钟", "分鐘", "دقائق", "דקות",
		"मिनट", "menit", "phút"
	}},
	{{
		"seconds", "segundos", "secondes", "Sekunden", "secondi",
		"segundos", "segundos", "сек.", "sek.", "saniye",
		"seconden", "sekunder", "sekunder", "sekunder", "sekuntia",
		"sekund", "másodperc", "secunde", "δευτερόλεπτα", "秒",
		"초", "秒", "秒", "ثوانٍ", "שניות",
		"सेकंड", "detik", "giây"
	}},
	{{
		"Sort", "Ordenar", "Trier", "Sortieren", "Ordina",
		"Ordenar", "Ordenar", "Сортировка", "Sortuj", "Sırala",
		"Sorteren", "Sortera", "Sorter", "Sortér", "Järjestä",
		"Řadit", "Rendezés", "Sortează", "Ταξινόμηση", "並び替え",
		"정렬", "排序", "排序", "فرز", "מיון",
		"क्रमबद्ध", "Urutkan", "Sắp xếp"
	}},
	{{
		"Clock display (App & Screensaver)", "Mostrar reloj (App y salvapantallas)", "Affichage de l'horloge (App et veille)", "Uhrzeitanzeige (App & Bildschirmschoner)", " Mostra orologio (App e salvaschermo)",
		"Exibir relógio (App e descanso de tela)", "Mostrar relógio (App e proteção de ecrã)", "Часы (приложение и заставка)", "Wyświetlanie zegara (aplikacja i wygaszacz)", "Saat görünümü (Uygulama ve Ekran Koruyucu)",
		"Klokweergave (App & schermbeveiliging)", "Klockvisning (App & skärmsläckare)", "Klokkevisning (App og skjermsparer)", "Urvisning (App og pauseskærm)", "Kellon näyttö (Sovellus ja näytönsäästäjä)",
		"Zobrazení hodin (Aplikace a spořič)", "Óra megjelenítése (App és képernyőkímélő)", "Afișare ceas (Aplicație și screensaver)", "Εμφάνιση ρολογιού (Εφαρμογή & προφύλαξη)", "時計表示 (アプリ＆スクリーンセーバー)",
		"시계 표시 (앱 및 화면 보호기)", "时钟显示 (应用与屏保)", "時鐘顯示 (應用與螢幕保護)", "عرض الساعة (التطبيق وشاشة التوقف)", "תצוגת שעון (אפליקציה ושומר מסך)",
		"घड़ी प्रदर्शन (ऐप और स्क्रीनसेवर)", "Tampilan jam (Aplikasi & Screensaver)", "Hiển thị đồng hồ (Ứng dụng & Màn hình chờ)"
	}},
	{{
		"Clock time format (12HR / 24HR)", "Formato de hora (12H / 24H)", "Format de l'heure (12H / 24H)", "Zeitformat der Uhr (12 Std. / 24 Std.)", "Formato orario (12 ore / 24 ore)",
		"Formato do relógio (12H / 24H)", "Formato da hora (12H / 24H)", "Формат времени (12 ч / 24 ч)", "Format czasu zegara (12-godz. / 24-godz.)", "Saat biçimi (12 Saat / 24 Saat)",
		"Tijdnotatie klok (12-uurs / 24-uurs)", "Tidsformat (12-tim / 24-tim)", "Klokkeformat (12-timers / 24-timers)", "Tidsformat (12-timers / 24-timers)", "Kellon aikamuoto (12 t / 24 t)",
		"Formát času (12h / 24h)", "Időformátum (12 órás / 24 órás)", "Format oră (12 ore / 24 ore)", "Μορφή ώρας (12ωρο / 24ωρο)", "時刻表示形式 (12時間 / 24時間)",
		"시간 형식 (12시간 / 24시간)", "时间格式 (12小时 / 24小时)", "時間格式 (12小時 / 24小時)", "تنسيق الوقت (12 ساعة / 24 ساعة)", "פורמט שעון (12 שעות / 24 שעות)",
		"समय प्रारूप (12 घंटे / 24 घंटे)", "Format waktu jam (12 Jam / 24 Jam)", "Định dạng giờ (12 giờ / 24 giờ)"
	}}
};

int g_current_lang = 0;
bool g_loaded = false;

void load_saved_lang() {
	if (g_loaded) return;
	g_loaded = true;
	std::string code;
	if (platform::read_file(platform::data_dir() + "language.cfg", code)) {
		while (!code.empty() && (code.back() == '\n' || code.back() == '\r' || code.back() == ' ')) code.pop_back();
		for (int i = 0; i < LANG_COUNT; i++) {
			if (code == LANGUAGES[i].code) {
				g_current_lang = i;
				return;
			}
		}
	}
}

void replace_all(std::string &str, const char *from, const char *to) {
	if (!from || !*from || !to) return;
	const size_t from_len = std::strlen(from);
	const size_t to_len = std::strlen(to);
	size_t pos = 0;
	while ((pos = str.find(from, pos)) != std::string::npos) {
		str.replace(pos, from_len, to);
		pos += to_len;
	}
}

bool is_digits_only(const std::string &s) {
	if (s.empty()) return false;
	for (char c : s) {
		if (c < '0' || c > '9') return false;
	}
	return true;
}

std::string translate_single_token(const std::string &utf8) {
	if (utf8.empty()) return utf8;
	const int total = static_cast<int>(StringId::TOTAL_STRINGS);
	for (int i = 0; i < total; i++) {
		if (utf8 == STRINGS_EN[i]) {
			return ALL_DICTS[g_current_lang][i];
		}
	}
	for (const ExtraPhrase &ep : EXTRA_EXACT) {
		if (utf8 == ep.en) {
			return t_for_lang(g_current_lang, ep.mapped_id);
		}
	}
	for (const MultiLangPhrase &mp : EXTRA_MULTI_PHRASES) {
		if (utf8 == mp.t[0]) {
			return mp.t[g_current_lang];
		}
	}

	// Leading controller glyph prefix handling ("▲/▼ Navigate", "✕ Activate", "○ Back", etc.)
	static const char *const GLYPH_PREFIXES[] = {
		"\xE2\x97\x80/\xE2\x96\xB6/\xE2\x96\xB2/\xE2\x96\xBC ",
		"\xE2\x96\xB2/\xE2\x96\xBC ",
		"\xE2\x97\x80/\xE2\x96\xB6 ",
		"L1/R1 ",
		"L2/R2 ",
		"OPTIONS ",
		"\xE2\x95\xB3 ",
		"\xE2\x97\x8B ",
		"\xE2\x96\xA1 ",
		"\xE2\x96\xB3 ",
		"\xE2\x96\xB6 ",
		"\xE2\x9C\x93 ",
		"+ "
	};
	for (const char *prefix : GLYPH_PREFIXES) {
		const size_t plen = std::strlen(prefix);
		if (utf8.compare(0, plen, prefix) == 0 && utf8.size() > plen) {
			const std::string rest = utf8.substr(plen);
			const std::string tr_rest = translate_single_token(rest);
			if (tr_rest != rest) {
				return std::string(prefix) + tr_rest;
			}
		}
	}

	// Numbered settings categories ("1. App Language & Translations", "2. Account & Session", etc.)
	if (utf8.size() > 3 && utf8[0] >= '1' && utf8[0] <= '6' && utf8[1] == '.' && utf8[2] == ' ') {
		const std::string rest = utf8.substr(3);
		return utf8.substr(0, 3) + translate_single_token(rest);
	}

	// Numeric unit suffixes: "5 minutes", "3 episodes", "85% Brightness", "100% UI", "5m Idle", "3 Ep Prompt"
	if (utf8.size() > 8 && utf8.substr(utf8.size() - 8) == " minutes") {
		const std::string num = utf8.substr(0, utf8.size() - 8);
		if (is_digits_only(num)) return num + " " + translate_single_token("minutes");
	}
	if (utf8.size() > 8 && utf8.substr(utf8.size() - 8) == " seconds") {
		const std::string num = utf8.substr(0, utf8.size() - 8);
		if (is_digits_only(num)) return num + " " + translate_single_token("seconds");
	}
	if (utf8.size() > 9 && utf8.substr(utf8.size() - 9) == " episodes") {
		const std::string num = utf8.substr(0, utf8.size() - 9);
		if (is_digits_only(num)) return num + " " + translate_single_token("Episodes");
	}
	if (utf8.size() > 12 && utf8.substr(utf8.size() - 12) == "% Brightness") {
		return utf8.substr(0, utf8.size() - 11);
	}
	// Trailing count in parentheses: "Directors (2)", "Main Cast (Top 10) (10)", "Delete (4)"
	if (utf8.size() > 4 && utf8.back() == ')') {
		const size_t open_p = utf8.rfind(" (");
		if (open_p != std::string::npos && open_p > 0) {
			const std::string inside = utf8.substr(open_p + 2, utf8.size() - open_p - 3);
			if (is_digits_only(inside)) {
				const std::string base = utf8.substr(0, open_p);
				const std::string tr_base = translate_single_token(base);
				if (tr_base != base) {
					return tr_base + " (" + inside + ")";
				}
			}
		}
	}

	// Dynamic prefix replacements ("Season 1", "Episode 2", "Director: ...", "Cast: ...", "Results for ...")
	if (utf8.compare(0, 7, "Season ") == 0) {
		return std::string(t(StringId::SEASON)) + " " + utf8.substr(7);
	}
	if (utf8.compare(0, 8, "Episode ") == 0) {
		return std::string(t(StringId::EPISODE)) + " " + utf8.substr(8);
	}
	if (utf8.compare(0, 12, "Results for ") == 0) {
		return std::string(t(StringId::RESULTS_FOR)) + " " + utf8.substr(12);
	}

	// Key: Value pairs ("Source: All Sources", "Genre: Action", "Sort: Recent", "Directors: ...", etc.)
	const size_t colon = utf8.find(": ");
	if (colon != std::string::npos && colon > 0 && colon < 28) {
		const std::string key = utf8.substr(0, colon);
		const std::string val = utf8.substr(colon + 2);
		std::string tr_key = key;
		if (key == "Director") tr_key = t(StringId::DIRECTOR);
		else if (key == "Directors") tr_key = translate_single_token("Directors");
		else if (key == "Producers") tr_key = translate_single_token("Producers");
		else if (key == "Writers") tr_key = translate_single_token("Writers");
		else if (key == "Cast") tr_key = t(StringId::CAST);
		else if (key == "Aired") tr_key = t(StringId::ARED);
		else if (key == "Sort") tr_key = translate_single_token("Sort");
		else if (key == "Genre" || key == "Genres") tr_key = translate_single_token("Genres & Origin");
		else tr_key = translate_single_token(key);

		const std::string tr_val = translate_single_token(val);
		if (tr_key != key || tr_val != val) {
			return tr_key + ": " + tr_val;
		}
	}

	return utf8;
}

} // namespace

int language_count() {
	return LANG_COUNT;
}

int current_language_index() {
	load_saved_lang();
	return g_current_lang;
}

const LanguageDef &language_def(int index) {
	if (index < 0 || index >= LANG_COUNT) return LANGUAGES[0];
	return LANGUAGES[index];
}

const LanguageDef &current_language() {
	load_saved_lang();
	return LANGUAGES[g_current_lang];
}

void set_language(int index, bool save) {
	if (index < 0 || index >= LANG_COUNT) index = 0;
	g_current_lang = index;
	g_loaded = true;
	if (save) {
		platform::write_file(platform::data_dir() + "language.cfg", std::string(LANGUAGES[index].code) + "\n");
	}
}

void set_language_by_code(const std::string &code, bool save) {
	for (int i = 0; i < LANG_COUNT; i++) {
		if (code == LANGUAGES[i].code) {
			set_language(i, save);
			return;
		}
	}
	set_language(0, save);
}

const char *t_for_lang(int lang_index, StringId id) {
	const int s = static_cast<int>(id);
	if (s < 0 || s >= static_cast<int>(StringId::TOTAL_STRINGS)) return "";
	if (lang_index < 0 || lang_index >= LANG_COUNT) lang_index = 0;
	return ALL_DICTS[lang_index][s];
}

const char *t(StringId id) {
	load_saved_lang();
	return t_for_lang(g_current_lang, id);
}

std::string translate_text(const std::string &utf8) {
	load_saved_lang();
	if (g_current_lang == 0 || utf8.empty()) return utf8;

	// Strip and preserve trailing "   ›" chevron used on Settings rows
	const std::string chevron_suffix = "   \xE2\x80\xBA";
	if (utf8.size() > chevron_suffix.size() &&
			utf8.compare(utf8.size() - chevron_suffix.size(), chevron_suffix.size(), chevron_suffix) == 0) {
		const std::string core = utf8.substr(0, utf8.size() - chevron_suffix.size());
		return translate_text(core) + chevron_suffix;
	}

	// Direct single-token match first (covers full sentences that contain " · ")
	const std::string direct = translate_single_token(utf8);
	if (direct != utf8) return direct;

	// Split composite strings joined by "  ·  " (e.g. Settings summaries and bottom controller hint bars)
	const std::string sep_wide = "  \xC2\xB7  ";
	if (utf8.find(sep_wide) != std::string::npos) {
		std::string result;
		size_t start = 0;
		while (true) {
			const size_t pos = utf8.find(sep_wide, start);
			const std::string part = (pos == std::string::npos) ? utf8.substr(start) : utf8.substr(start, pos - start);
			if (!result.empty()) result += sep_wide;
			result += translate_single_token(part);
			if (pos == std::string::npos) break;
			start = pos + sep_wide.size();
		}
		if (result != utf8) return result;
	}

	// Fallback substring replacement for Home catalog headers & mixed controller bars
	if (utf8.find("\xC2\xB7") != std::string::npos || utf8.find("  ") != std::string::npos ||
			utf8.find("Popular") != std::string::npos || utf8.find("Featured") != std::string::npos) {
		std::string out = utf8;
		replace_all(out, "Popular \xE2\x80\x94 Movie", (std::string(t(StringId::MOVIES))).c_str());
		replace_all(out, "Popular \xE2\x80\x94 Series", (std::string(t(StringId::SERIES))).c_str());
		replace_all(out, "Featured \xE2\x80\x94 Movie", (std::string(t(StringId::MOVIES))).c_str());
		replace_all(out, "Featured \xE2\x80\x94 Series", (std::string(t(StringId::SERIES))).c_str());
		replace_all(out, "Play / Pause", t(StringId::PLAY_PAUSE));
		replace_all(out, "Audio & subtitles", t(StringId::AUDIO_AND_SUBS));
		replace_all(out, "Remove from Library", t(StringId::REMOVE_FROM_LIBRARY));
		replace_all(out, "Clear Entire Library", t(StringId::DELETE_ENTIRE_LIBRARY));
		replace_all(out, "Select All", t(StringId::SELECT_ALL));
		replace_all(out, "Deselect All", t(StringId::DESELECT_ALL));
		replace_all(out, "Delete Selected", t(StringId::DELETE_SELECTED));
		replace_all(out, "Backspace", t(StringId::BACKSPACE));
		replace_all(out, "Options", t(StringId::OPTIONS));
		replace_all(out, "Confirm", t(StringId::CONFIRM));
		replace_all(out, "Cancel", t(StringId::CANCEL));
		replace_all(out, "Select", t(StringId::SELECT));
		replace_all(out, "Search", t(StringId::SEARCH_ACTION));
		replace_all(out, "Delete", t(StringId::DELETE_ACTION));
		replace_all(out, "Remove", t(StringId::REMOVE));
		replace_all(out, "Volume", t(StringId::VOLUME));
		replace_all(out, "Space", t(StringId::SPACE));
		replace_all(out, "Enter", t(StringId::ENTER));
		replace_all(out, "Clear", t(StringId::CLEAR));
		replace_all(out, "Close", t(StringId::CLOSE));
		replace_all(out, "Back", t(StringId::BACK));
		replace_all(out, "Seek", t(StringId::SEEK));
		return out;
	}

	return utf8;
}

} // namespace i18n

