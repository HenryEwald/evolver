// replace-probe FILE COUNT HOLD_MS: how often AtomicWrite::replace fails over an existing file
#include "atomicwrite.h"
#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QMap>
#include <cstdio>
#include <windows.h>
#include <thread>
#include <atomic>
int main(int c,char **v){QCoreApplication a(c,v);const QString p=QString::fromLocal8Bit(v[1]);const int n=atoi(v[2]),hold=c>3?atoi(v[3]):0;
 int bad=0;qint64 worst=0;QMap<QString,int> why;QString e;AtomicWrite::replace(p,"start",&e);
 for(int i=0;i<n;++i){HANDLE h=INVALID_HANDLE_VALUE;std::thread t;
  if(hold){h=CreateFileW((LPCWSTR)QDir::toNativeSeparators(p).utf16(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,0,nullptr);t=std::thread([=]{Sleep(hold);CloseHandle(h);});}
  QElapsedTimer s;s.start();const bool ok=AtomicWrite::replace(p,QByteArray(20000,char('a'+i%26)),&e);worst=qMax(worst,s.elapsed());if(t.joinable())t.join();
  if(!ok){++bad;++why[e.mid(p.size())];}}
 printf("%d of %d failed, slowest %lld ms\n",bad,n,worst);for(auto i=why.begin();i!=why.end();++i)printf("  %d x %s\n",i.value(),qPrintable(i.key()));return 0;}
