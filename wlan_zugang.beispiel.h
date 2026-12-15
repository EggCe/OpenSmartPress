/*
 * wlan_zugang.beispiel.h - Vorlage für die WLAN-Zugangsdaten
 *
 * Optional, nur für die Entwicklung: Diese Datei nach "wlan_zugang.h" kopieren und dort SSID und
 * Passwort eintragen. Die Werte gelten, solange keine Zugangsdaten in /wlan.bin gespeichert sind
 * (Seite /wlan, Einrichtungs-Hotspot oder 'wlan netz/pw/ok'). Ohne wlan_zugang.h startet ein neues
 * Gerät im offenen Einrichtungs-Hotspot "OpenSmartPress-XXXX" (README, Abschnitt "WLAN einrichten").
 * wlan_zugang.h steht in .gitignore und wird nicht ins Repository übernommen.
 * Der Pico 2 W unterstützt nur 2,4-GHz-Netze.
 */
#pragma once

static const char WLAN_SSID[]     = "MEIN_WLAN";
static const char WLAN_PASSWORT[] = "MEIN_PASSWORT";

// Gerätename im Netz: Weboberfläche dann unter http://opensmartpress.local
// (falls .local nicht funktioniert: IP-Adresse aus dem seriellen Monitor)
static const char WLAN_HOSTNAME[] = "opensmartpress";
