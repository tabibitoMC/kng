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
    {"Escritorio","Pampa","Pampa"},
    {"Documentos","Qillqakuna","Qillqakuna"},
    {"Imagenes","Rikch'aykuna","Rikchaykuna"},
    {"Descargas","Uraykachisqakuna","Urachishqakuna"},
    {"Papelera","Qupa","Qupa"},
    {"Lugares","Kitikuna","Kitikuna"},
    {"Nombre","Suti","Shuti"},
    {"Tipo","Rikch'aq","Rikchaq"},
    {"Tamano","Hatun kay","Hatun kay"},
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
    {"Comprimir","Huñuy","Huñuy"},
    {"Eliminar","Chinkachiy","Chinkachiy"},
    {"Eliminar para siempre","Wiñaypaq chinkachiy","Wiñaypaq chinkachiy"},
    {"Enviado a la Papelera","Qupaman kachasqa","Qupaman kachashqa"},
    {"Guardar","Waqaychay","Waqaychay"},
    {"Guardar ahora","Kunan waqaychay","Kanan waqaychay"},
    {"Guardado","Waqaychasqa","Waqaychashqa"},
    {"Vaciar Papelera","Qupata ch'usaqyachiy","Qupata chusaqyachiy"},
    {"Abrir terminal aqui","Kaypi kamachiqta kichay","Kaychaw kamachiqta kichay"},
    {"Extraer aqui","Kaypi hurquy","Kaychaw hurquy"},
    {"Propiedades","Imayna kasqan","Imanuy kashqan"},
    {"Actualizar","Musuqchay","Mushuqchay"},
    {"Ayuda","Yanapay","Yanapay"},
    /* menu de apagado y barra */
    {"Apagar","Tukuchiy","Ushachiy"},
    {"Reiniciar","Musuqmanta qallariy","Mushuqpita qallay"},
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
    {"Color de acento","Llimp'i","Llimpi"},
    {"Fondo de pantalla","Pampa rikch'ay","Pampa rikchay"},
    {"Hora","Ura","Ura"},
    {"Estilo visual","Imayna rikch'akun","Imanuy rikchakun"},
    {"Efectos","Sumaqchaykuna","Shumaqchaykuna"},
    {"Animaciones","Kuyuykuna","Kuyuykuna"},
    {"Transparencias","Qhispi","Qispi"},
    {"Reducir movimiento","Pisi kuyuy","Ichik kuyuy"},
    {"Menos transparencia","Pisi qhispi","Ichik qispi"},
    {"Ordenar los iconos","Iconokunata allichay","Iconokunata allichay"},
    {"Iconos del escritorio","Pampapa iconokunan","Pampapa iconokunan"},
    {"Ver y usar mejor","Aswan allinta qhaway","Mas allita rikay"},
    {"Conexion por cable (Ethernet)","Waskawan tinkiy (Ethernet)","Waskawan tinkiy (Ethernet)"},
    {"Volver a conectar (DHCP)","Wakmanta tinkiy (DHCP)","Yapay tinkiy (DHCP)"},
    {"Probar internet","Internetta qhaway","Internetta rikay"},
    {"Ver detalles","Llapanta qhaway","Llapanta rikay"},
    {"Buscar actualizaciones","Musuqkunata maskay","Mushuqkunata ashiy"},
    {"Idioma","Simi","Shimi"},
    {"Posicion de la barra","Barrapa kitin","Barrapa kitin"},
    {"Abajo","Uray","Ura"},
    {"Arriba","Hanay","Hana"},
    {"Izquierda","Lluq'i","Lloqi"},
    {"Derecha","Paña","Paña"},
    /* cuenta e inicio de sesion */
    {"Usuario","Llamk'aq","Llamkaq"},
    {"Contrasena","Pakasqa simi","Pakashqa shimi"},
    {"Contrasena incorrecta","Pakasqa simi mana allinchu","Pakashqa shimi mana allitsu"},
    {"Escribe tu contrasena y pulsa Intro","Pakasqa simiykita qillqay, Intro ñit'iy","Pakashqa shimiykita qillqay, Intro tanqay"},
    {"Cambiar contrasena","Pakasqa simita tikray","Pakashqa shimita trukay"},
    {"Crear usuario","Llamk'aqta kamay","Llamkaqta kamay"},
    {"Quitar usuario","Llamk'aqta qichuy","Llamkaqta qichuy"},
    {"Inicio de sesion","Yaykuy","Yaykuy"},
    /* juego y varios */
    {"Fin del juego","Pukllay tukukunña","Pukllay ushakashqa"},
    {"Hecho con orgullo en el Perú","Perú suyupi hatunchakuywan ruwasqa","Perú suyuchaw hatunyakuywan rurashqa"},
    {"Sistema operativo propio, hecho en el Perú","Kikinchik sistema, Perú suyupi ruwasqa","Kikintsik sistema, Perú suyuchaw rurashqa"},
    {"Memoria","Yuyay","Yarpay"},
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
