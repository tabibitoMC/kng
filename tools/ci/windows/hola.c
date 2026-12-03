/* hola.c — programa de Windows (consola) para probar la capa de Windows de Virú OS. x86_64-w64-mingw32-gcc -O2 hola.c -o hola.exe */
#include <windows.h>
#include <stdio.h>
int main(int argc,char **argv){
    SYSTEMTIME t; GetLocalTime(&t);
    char dir[MAX_PATH]; GetCurrentDirectoryA(MAX_PATH,dir);
    HANDLE f=CreateFileA("C:\\prueba-viru.txt",GENERIC_WRITE|GENERIC_READ,0,0,CREATE_ALWAYS,0,0); DWORD w=0,r=0; char buf[64]={0};
    WriteFile(f,"archivo-ok",10,&w,0); SetFilePointer(f,0,0,FILE_BEGIN); ReadFile(f,buf,10,&r,0); CloseHandle(f);
    void *m=VirtualAlloc(0,64<<20,MEM_COMMIT|MEM_RESERVE,PAGE_READWRITE); memset(m,7,64<<20);
    DWORD tid; HANDLE th=CreateThread(0,0,(LPTHREAD_START_ROUTINE)(void*)Sleep,(void*)50,0,&tid); WaitForSingleObject(th,5000);
    printf("hola desde Windows: %d argumentos, %04d-%02d-%02d, dir %s, %s, memoria %s, hilo ok\n",argc,t.wYear,t.wMonth,t.wDay,dir,buf,((char*)m)[1234]==7?"ok":"MAL");
    return 42;
}
