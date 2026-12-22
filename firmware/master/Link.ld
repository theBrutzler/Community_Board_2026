/* Kopie von vendor/wch/SRC/Ld/Link.ld (WCH, Apache 2.0) mit Overlay fuer BLE-Heap und Tamaguino, siehe unten.
   Firmware ab APP_BASE = 0x4000 (src/bootcfg.h), der USB-Bootloader liegt davor. */
ENTRY( _start )

MEMORY
{
 
	FLASH (rx) : ORIGIN = 0x00004000, LENGTH = 224K   /* ab APP_BASE (src/bootcfg.h), davor der USB-Bootloader (boot/) */
	RAM (xrw) : ORIGIN = 0x20000000, LENGTH = 12K 
}

SECTIONS
{
	.init :
	{
		_sinit = .;
		. = ALIGN(4);
		KEEP(*(SORT_NONE(.init)))
		. = ALIGN(4);
		_einit = .;
	} >FLASH AT>FLASH
	
    .highcode_initlalign :  
    {       
        . = ALIGN(4);
        PROVIDE(_highcode_init_lma = .); 
    } >FLASH AT>FLASH 
    
    .highcodelalign :  
    {       
        . = ALIGN(4);
        PROVIDE(_highcode_lma = .); 
    } >FLASH AT>FLASH 
    
    .highcode : 
    {
        . = ALIGN(4);
        PROVIDE(_highcode_vma_start = .);
        . = ALIGN(1024);
        *(.vector);
        *(.highcode);
        *(.highcode.*);
		. = ALIGN(4); 
        PROVIDE(_highcode_vma_end = .);
    } >RAM AT>FLASH
     
	.text :
	{
		. = ALIGN(4);
		KEEP(*(SORT_NONE(.handle_reset)))
		*(.text)
		*(.text.*)
		*(.rodata)
		*(.rodata*)
  *(.sdata2.*)
		*(.glue_7)
		*(.glue_7t)
		*(.gnu.linkonce.t.*)
		. = ALIGN(4);
	} >FLASH AT>FLASH 

	.fini :
	{
		KEEP(*(SORT_NONE(.fini)))
		. = ALIGN(4);
	} >FLASH AT>FLASH

	PROVIDE( _etext = . );
	PROVIDE( _eitcm = . );	

	.preinit_array  :
	{
	  PROVIDE_HIDDEN (__preinit_array_start = .);
	  KEEP (*(.preinit_array))
	  PROVIDE_HIDDEN (__preinit_array_end = .);
	} >FLASH AT>FLASH 
	
	.init_array     :
	{
	  PROVIDE_HIDDEN (__init_array_start = .);
	  KEEP (*(SORT_BY_INIT_PRIORITY(.init_array.*) SORT_BY_INIT_PRIORITY(.ctors.*)))
	  KEEP (*(.init_array EXCLUDE_FILE (*crtbegin.o *crtbegin?.o *crtend.o *crtend?.o ) .ctors))
	  PROVIDE_HIDDEN (__init_array_end = .);
	} >FLASH AT>FLASH 
	
	.fini_array     :
	{
	  PROVIDE_HIDDEN (__fini_array_start = .);
	  KEEP (*(SORT_BY_INIT_PRIORITY(.fini_array.*) SORT_BY_INIT_PRIORITY(.dtors.*)))
	  KEEP (*(.fini_array EXCLUDE_FILE (*crtbegin.o *crtbegin?.o *crtend.o *crtend?.o ) .dtors))
	  PROVIDE_HIDDEN (__fini_array_end = .);
	} >FLASH AT>FLASH 
	
	.ctors          :
	{
	  /* gcc uses crtbegin.o to find the start of
	     the constructors, so we make sure it is
	     first.  Because this is a wildcard, it
	     doesn't matter if the user does not
	     actually link against crtbegin.o; the
	     linker won't look for a file to match a
	     wildcard.  The wildcard also means that it
	     doesn't matter which directory crtbegin.o
	     is in.  */
	  KEEP (*crtbegin.o(.ctors))
	  KEEP (*crtbegin?.o(.ctors))
	  /* We don't want to include the .ctor section from
	     the crtend.o file until after the sorted ctors.
	     The .ctor section from the crtend file contains the
	     end of ctors marker and it must be last */
	  KEEP (*(EXCLUDE_FILE (*crtend.o *crtend?.o ) .ctors))
	  KEEP (*(SORT(.ctors.*)))
	  KEEP (*(.ctors))
	} >FLASH AT>FLASH 
	
	.dtors          :
	{
	  KEEP (*crtbegin.o(.dtors))
	  KEEP (*crtbegin?.o(.dtors))
	  KEEP (*(EXCLUDE_FILE (*crtend.o *crtend?.o ) .dtors))
	  KEEP (*(SORT(.dtors.*)))
	  KEEP (*(.dtors))
	} >FLASH AT>FLASH 

	.dlalign :
	{
		. = ALIGN(4); 
		PROVIDE(_data_lma = .);
	} >FLASH AT>FLASH

	.data :
	{
		. = ALIGN(4); 
		PROVIDE(_data_vma = .);
    	*(.gnu.linkonce.r.*)
    	*(.data .data.*)
    	*(.gnu.linkonce.d.*)
		. = ALIGN(8);
    	PROVIDE( __global_pointer$ = . + 0x800 );
    	*(.sdata .sdata.*)
    	*(.gnu.linkonce.s.*)
    	. = ALIGN(8);
    	*(.srodata.cst16)
    	*(.srodata.cst8)
    	*(.srodata.cst4)
    	*(.srodata.cst2)
    	*(.srodata .srodata.*)
    	. = ALIGN(4);
		PROVIDE( _edata = .);
	} >RAM AT>FLASH

	.bss :
	{
		. = ALIGN(4);
		PROVIDE( _sbss = .);
  	    *(.sbss*)
        *(.gnu.linkonce.sb.*)
		*(.bss*)
     	*(.gnu.linkonce.b.*)		
		*(COMMON*)
		. = ALIGN(4);
		PROVIDE( _ebss = .);
	} >RAM AT>FLASH

	/* Eigene Ergaenzung: Startfunktionen (.initcode, nur beim Start, main() kopiert sie aus dem Flash) und spaete Puffer
	   (.lateram, erst nach HAL_Init() benutzt, NOBITS) teilen sich denselben RAM, siehe src/lateram.h. */
	OVERLAY : NOCROSSREFS
	{
		.initcode
		{
			PROVIDE(_initcode_vma = .);
			*(.initcode .initcode.*)
			. = ALIGN(4);
			PROVIDE(_initcode_vend = .);
		}
		.lateram
		{
			PROVIDE(_lateram_start = .);
			*(.lateram)
			. = ALIGN(4);
			PROVIDE(_lateram_end = .);
		}
	} >RAM AT>FLASH
	PROVIDE(_initcode_lma = LOADADDR(.initcode));

	/* Eigene Ergaenzung (Firmware, Projekt USB-PD-Lernboard): BLE-Heap MEM_BUF und die Variablen von Tamaguino
	   teilen sich denselben RAM. Beide werden nie gleichzeitig benutzt (Tamaguino laeuft ohne BLE).
	   .tamadata/.tamabss entstehen per objcopy aus den Tamaguino-Objekten (Makefile), Tamaguino_Run()
	   kopiert .tamadata aus dem Flash und loescht .tamabss. MEM_BUF ist NOBITS (kein Flash-Abbild). */
	OVERLAY : NOCROSSREFS
	{
		.blebuf { *(.blebuf) }
		.tamaram
		{
			PROVIDE(_tama_start = .);
			*(.tamadata)
			. = ALIGN(4);
			PROVIDE(_tama_dend = .);
			*(.tamabss)
			. = ALIGN(4);
			PROVIDE(_tama_end = .);
		}
	} >RAM AT>FLASH
	PROVIDE(_tama_lma = LOADADDR(.tamaram));

	PROVIDE( _end = .);
	PROVIDE( end = . );
	
	.stack ORIGIN(RAM)+LENGTH(RAM) :
	{
		. = ALIGN(4);
		PROVIDE(_eusrstack = . );
	} >RAM  
}



