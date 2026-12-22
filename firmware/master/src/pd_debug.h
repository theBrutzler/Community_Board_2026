// PD-Fehlersuche (nur Build "make -C master dbg"): Zaehler, CC-Spannungen, Rohintervalle und Selbsttest als
// Log-Zeilen. Sie gehen zusaetzlich per I2C an die Debug-Bruecke im Slave (make -C slave dbg) und von dort zum PC.
#ifndef PD_DEBUG_H
#define PD_DEBUG_H

void PdDebug_Tick10ms(void);        // aus dem 10-ms-Task; hoechstens eine Zeile je Aufruf

#endif
