void portRead() {
    static int pos = 0;
    char ch;

    if (fd == -1) {
        sleep(1);
        open_port();
        return;
    }

    int bytes = read(fd, &ch, 1);

    if (bytes == 1) {
        if (ch == '\r') return;
        if (ch == '\n') {
            bRead[pos] = '\0';
            if (pos > 10 && bRead[0] == '{') {
                edit_file();
            }
            pos = 0;
        } else {
            if (pos < BUFSIZE - 1) {
                bRead[pos++] = ch;
            } else {
                pos = 0;
            }
        }
    } else if (bytes == 0) {
        usleep(10000);
    } else {
        if (errno == EINTR || errno == EAGAIN) return;
        close(fd);
        fd = -1;
        pos = 0;
        unlink(folderFile_ardu); // Видаляємо застарілі дані при обриві USB-порту
        sleep(1);
        open_port();
    }
}