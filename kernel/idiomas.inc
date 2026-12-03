/* idiomas.inc - textos de la interfaz en Español, Quechua sureño (Chanka/Qusqu, el mas hablado del Perú)
 * y Quechua de Huánuco (Quechua I, Huallaga: -chaw, -shqa, -pita, sh, sin glotalizadas).
 * OJO: traduccion aproximada hecha sin hablante nativo; conviene que la revise alguien que hable cada variedad.
 * Como funciona: gui.c redefine text(), text_bold(), text_w()... para pasar cada texto por trd(); si el texto
 * exacto esta en la tabla se muestra traducido, si no, sale en español. Añadir una fila = traducir un texto mas. */
static int idioma;                                                 /* 0 español, 1 quechua sureño, 2 quechua de Huánuco */
#define NIDIOMAS 3
static const char *IDIOMA_N[NIDIOMAS]={"Español","Runasimi (sur)","Runashimi (Huánuco)"};
typedef struct { const char *es,*qu,*quh; } Trad;
static const Trad TRAD[]={
    /* dock y programas */
    {"Inicio","Qallariy","Qallay"},
    {"Navegador","Llika maskaq","Llika ashiq"},
    {"Navegador web","Llika maskaq","Llika ashiq"},
    {"Archivos","Waqaychasqakuna","Waqaychashqakuna"},
    {"Terminal","Kamachiq","Kamachiq"},
    {"Notas","Yuyarinakuna","Yarpanakuna"},
    {"Calculadora","Yupana","Yupana"},
    {"Snake","Mach'aqway","Machaqway"},
    {"Ajustes","Allichana","Allichana"},
    {"Configuracion","Allichana","Allichana"},
    {"Monitor","Qhawana","Rikana"},
    {"Monitor del sistema","Sistemata qhawana","Sistemata rikana"},
    {"Programas","Programakuna","Programakuna"},
    {"Programas de Linux","Linux programakuna","Linux programakuna"},
    {"Programa de Linux","Linux programa","Linux programa"},
    {"Visor de texto","Qillqa qhawana","Qillqa rikana"},
    {"Acerca de Virú OS","Virú OS-manta willakuy","Virú OS-pita willakuy"},
    /* lugares y carpetas */
    {"Escritorio","Qillqana pata","Qillqana pata"},
    {"Documentos","Qillqakuna","Qillqakuna"},
    {"Imagenes","Rikch'aykuna","Retratukuna"},
    {"Descargas","Uraykachisqakuna","Urachishqakuna"},
    {"Papelera","Qupa churana","Qupa churana"},
    {"Lugares","Kitikuna","Kitikuna"},
    {"Nombre","Suti","Shuti"},
    {"Tipo","Laya","Laya"},
    {"Tamano","Hatun kaynin","Hatun kaynin"},
    {"Carpeta","Q'ipi","Qipi"},
    {"Otros","Wakinkuna","Wakinkuna"},
    /* acciones */
    {"Abrir","Kichay","Kichay"},
    {"Nuevo","Musuq","Mushuq"},
    {"Nueva carpeta","Musuq q'ipi","Mushuq qipi"},
    {"Cortar","Kuchuy","Kuchuy"},
    {"Copiar","Kikinchay","Kikinchay"},
    {"Pegar","K'askachiy","Laqachiy"},
    {"Renombrar","Sutinta tikray","Shutinta trukay"},
    {"Comprimir","Ñit'iy","Ñitiy"},
    {"Eliminar","Chinkachiy","Chinkachiy"},
    {"Eliminar para siempre","Wiñaypaq chinkachiy","Wiñaypaq chinkachiy"},
    {"Enviado a la Papelera","Qupa churanaman kachasqa","Qupa churanaman kachashqa"},
    {"Guardar","Waqaychay","Waqaychay"},
    {"Guardar ahora","Kunan waqaychay","Kanan waqaychay"},
    {"Guardado","Waqaychasqa","Waqaychashqa"},
    {"Vaciar Papelera","Qupa churanata ch'usaqyachiy","Qupa churanata chusaqyachiy"},
    {"Abrir terminal aqui","Kaypi kamachiqta kichay","Kaychaw kamachiqta kichay"},
    {"Extraer aqui","Kaypi hurquy","Kaychaw hurquy"},
    {"Propiedades","Imayna kasqan","Imanuy kashqan"},
    {"Actualizar","Musuqchay","Mushuqchay"},
    {"Ayuda","Yanapay","Yanapay"},
    /* menu de apagado y barra */
    {"Apagar","Wañuchiy","Wañuchiy"},
    {"Reiniciar","Musuqmanta qallariy","Yapay qallay"},
    {"Bloquear","Wichq'ay","Wichqay"},
    {"Bloquear ahora","Kunan wichq'ay","Kanan wichqay"},
    {"Archivo","Qillqa","Qillqa"},
    {"Edicion","Allichay","Allichay"},
    {"Ver","Qhaway","Rikay"},
    {"Ventana","T'uqu","Tuqu"},
    {"Red: conectada","Llika: tinkisqa","Llika: tinkishqa"},
    {"Red: sin conexion","Llika: mana tinkisqa","Llika: mana tinkishqa"},
    {"Conectada","Tinkisqa","Tinkishqa"},
    {"Sin conexion","Mana tinkisqa","Mana tinkishqa"},
    /* ajustes */
    {"General","Llapanpaq","Llapanpaq"},
    {"Pantalla","Rikuchina","Rikachina"},
    {"Almacenamiento","Waqaychana","Waqaychana"},
    {"Sistema","Sistema","Sistema"},
    {"Cuenta","Sutiyki","Shutiyki"},
    {"Red","Llika","Llika"},
    {"Accesibilidad","Yanapakuy","Yanapakuy"},
    {"Color de acento","Llimp'i","Tullpu"},
    {"Fondo de pantalla","Qhipa rikch'ay","Qipa retratu"},
    {"Hora","Ura","Ura"},
    {"Estilo visual","Imayna rikch'akun","Imanuy rikakun"},
    {"Efectos","Sumaqchaykuna","Shumaqchaykuna"},
    {"Transparencias","Qhispi","Qispi"},
    {"Reducir movimiento","Pisi kuyuy","Ichik kuyuy"},
    {"Menos transparencia","Pisi qhispi","Ichik qispi"},
    {"Ordenar los iconos","Iconokunata allichay","Iconokunata allichay"},
    {"Iconos del escritorio","Qillqana patapa iconokunan","Qillqana patapa iconokunan"},
    {"Ver y usar mejor","Aswan allinta qhaway","Mas allita rikay"},
    {"Conexion por cable (Ethernet)","Waskawan tinkiy (Ethernet)","Waskawan tinkiy (Ethernet)"},
    {"Volver a conectar (DHCP)","Musuqmanta tinkiy (DHCP)","Yapay tinkiy (DHCP)"},
    {"Probar internet","Llikata qhaway","Llikata rikay"},
    {"Ver detalles","Llapanta qhaway","Llapanta rikay"},
    {"Buscar actualizaciones","Musuqkunata maskay","Mushuqkunata ashiy"},
    {"Idioma","Simi","Shimi"},
    {"Posicion de la barra","Barrapa kitin","Barrapa kitin"},
    {"Abajo","Uray","Ura"},
    {"Arriba","Hanay","Hana"},
    {"Izquierda","Lluq'i","Ichuq"},
    {"Derecha","Paña","Alliq"},
    /* cuenta e inicio de sesion */
    {"Usuario","Apaykachaq","Apaykachaq"},
    {"Contrasena","Pakasqa simi","Pakashqa shimi"},
    {"Contrasena incorrecta","Pakasqa simiqa manam allinchu","Pakashqa shimiqa manam allitsu"},
    {"Escribe tu contrasena y pulsa Intro","Pakasqa simiykita qillqay, hinaspa Intro ñit'iy","Pakashqa shimiykita qillqay, tsaypita Intro tanqay"},
    {"Cambiar contrasena","Pakasqa simita tikray","Pakashqa shimita trukay"},
    {"Crear usuario","Apaykachaqta kamay","Apaykachaqta ruray"},
    {"Quitar usuario","Apaykachaqta qichuy","Apaykachaqta qechuy"},
    {"Inicio de sesion","Yaykuy","Yaykuy"},
    /* juego y varios */
    {"Fin del juego","Pukllay tukukunña","Pukllay ushakashqa"},
    {"Hecho con orgullo en el Perú","Perú suyupi kusisqa sunquwan ruwasqa","Perú suyuchaw kushishqa shunquwan rurashqa"},
    {"Sistema operativo propio, hecho en el Perú","Kikinchik sistema, Perú suyupi ruwasqa","Kikintsik sistema, Perú suyuchaw rurashqa"},
    {"Memoria","Yuyay","Yarpay"},
    /* sonido */
    {"Sonido","Uyariy","Wiyay"},
    {"Volumen","Kallpan","Kallpan"},
    {"Probar sonido","Uyariyta qhaway","Wiyayta rikay"},
    {"Sin sonido","Mana uyariyniyuq","Mana wiyayniyuq"},
    {"Salida de sonido","Uyariy lluqsina","Wiyay yarqana"},
    {"Sonidos del sistema","Sistemapa uyariyninkuna","Sistemapa wiyayninkuna"},
    /* fecha y hora, inicio y apagado */
    {"Fecha y hora","P'unchaw, ura","Punchaw, ura"},
    {"Hora actual","Kunan ura","Kanan ura"},
    {"Poner la hora a mano","Urata makiwan churay","Urata makiwan churay"},
    {"Reloj de 24 horas","24 urayuq relojo","24 urayuq relojo"},
    {"Inicio y apagado","Qallariy, wañuchiy","Qallay, wañuchiy"},
    {"Animaciones","Kuyuykuna","Kuyuykuna"},
    {"Animacion al encender","Qallariypi kuyuy","Qallaychaw kuyuy"},
    {"Animacion al apagar","Wañuchiypi kuyuy","Wañuchiychaw kuyuy"},
    {"Al encender","Qallariypi","Qallaychaw"},
    {"Ir a Cuenta","Sutiykiman riy","Shutiykiman ayway"},
    {"Apagar el equipo","Computadorata wañuchiy","Computadorata wañuchiy"},
    {"Apagando...","Wañuchichkan...","Wañuchiykan..."},
    {"Reiniciando...","Musuqmanta qallarichkan...","Yapay qallaykan..."},
    {"Hasta pronto","Tupananchikkama","Tinkunantsikyaq"},
    /* menu Inicio, visor, capturas */
    {"Escribe para buscar programas","Programakunata maskanaykipaq qillqay","Programakunata ashinaykipaq qillqay"},
    {"Aplicaciones","Ruranakuna","Ruranakuna"},
    {"Acerca de","Willakuy","Willakuy"},
    {"Usuario local","Kaypi apaykachaq","Kaychaw apaykachaq"},
    {"Nada con ese nombre","Mana imapas kay sutiwanqa","Mana imapis kay shutiwanqa"},
    {"Resultados (Intro abre el primero)","Tarisqakuna (Intro: ñawpaqtaña kichan)","Tarishqakuna (Intro: puntataña kichan)"},
    {"Visor de imagenes","Rikch'ay qhawana","Retratu rikana"},
    {"Poner de fondo","Qhipaman churay","Qipaman churay"},
    {"Fondo de pantalla cambiado","Qhipa rikch'ay tikrasqa","Qipa retratu trukashqa"},
    /* rendimiento */
    {"Rendimiento","Usqhay kay","Utqay kay"},
    {"Automatico","Kikinmanta","Kikinpita"},
    {"Maxima calidad","Aswan sumaq","Mas shumaq"},
    {"Ligero (PC lenta)","Llamp'u (PC pisi)","Llampu (PC ichik)"},
    {"Disco","Disco","Disco"},
};
#define NTRAD ((int)(sizeof TRAD/sizeof TRAD[0]))
static short trh[512]; static int trh_ok;
static uint32_t tr_hash(const char *s){ uint32_t h=2166136261u; while(*s){ h^=(unsigned char)*s++; h*=16777619u; } return h; }
static const char *trd(const char *s){
    if(!idioma||!s) return s;
    if(!trh_ok){ for(int i=0;i<512;i++) trh[i]=-1;
        for(int i=0;i<NTRAD;i++){ uint32_t h=tr_hash(TRAD[i].es)&511; while(trh[h]>=0) h=(h+1)&511; trh[h]=(short)i; }
        trh_ok=1; }
    uint32_t h=tr_hash(s)&511;
    while(trh[h]>=0){ const Trad *t=&TRAD[trh[h]]; if(!k_strcmp(t->es,s)) return idioma==1?t->qu:t->quh; h=(h+1)&511; }
    return s;
}
/* todo texto que dibuja la interfaz pasa por la tabla (el navegador web y gfx.c no) */
#define text(x,y,s,c)          (text)(x,y,trd(s),c)
#define text_bold(x,y,s,c)     (text_bold)(x,y,trd(s),c)
#define text_big(x,y,s,c)      (text_big)(x,y,trd(s),c)
#define text_w(s)              (text_w)(trd(s))
#define text_scaled(x,y,s,c,h) (text_scaled)(x,y,trd(s),c,h)
#define text_scaled_w(s,h)     (text_scaled_w)(trd(s),h)
