static void deliver_change(unsigned index,const wchar_t *path,ULONGLONG now)
{
    assert(config_watch.directory);
    for (unsigned i=0;i<32;++i) {
        DWORD delay=config_watch.file[index].pending ? 10 : 1500;
        if (WaitForSingleObject(config_watch.io.hEvent,delay)!=WAIT_OBJECT_0) break;
        service_config_watch(path,now-ConfigSettleMs);
    }
    assert(config_watch.file[index].pending);
}

static void close_test_watch(void)
{
    DWORD bytes;
    CancelIoEx(config_watch.directory,&config_watch.io);
    GetOverlappedResult(config_watch.directory,&config_watch.io,&bytes,TRUE);
    assert(CloseHandle(config_watch.directory) && CloseHandle(config_watch.io.hEvent));
    config_watch=(ConfigWatch){0};
}
