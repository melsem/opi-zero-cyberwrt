void open_file(void) {
  FILE *tempfile;
  char *tempbuf;
  long size;

  if ((tempfile = fopen(konf_file_path, "r")) == NULL) {
    tfail = 1; // флаг отсутствия файла (Error Code #1)
    printf("Error read file\n");
    error_log("Error read file");
  } else {
    tfail = 0; // флаг присутствия файла

    fseek(tempfile, 0, SEEK_END);
    size = ftell(tempfile);
    rewind(tempfile);

    if (size >= (long)sizeof(tempraw)) {
      size = sizeof(tempraw) - 1;
    }

    tempbuf = calloc(size + 1, 1);
    if (tempbuf != NULL) {
      fread(tempbuf, 1, size, tempfile);
      tempbuf[size] = '\0';
      strcpy(tempraw, tempbuf);
      free(tempbuf);
    }
    fclose(tempfile);
  }
}

void read_conf(int rf) {
  open_file();
  int buff = strlen(tempraw);

  if (tfail != 1) {
    char *sp = "t_file";
    int i, tst;

    if (rf == 0) sp = "speed";       /* speed */
    else if (rf == 1) sp = "t_file"; /* t_file */
    else if (rf == 2) sp = "devPort";/* devPort */
    tst = strlen(sp);

    for (i = 0; i < buff; i++) {
      int st = 0, ii = i;
      while ((tempraw[ii] == sp[st]) && (st < tst)) {
        st += 1;
        ii += 1;
      }

      if (st == tst) { /* READ conf_file: speed - t_file - devPort */
        while ((tempraw[ii] == ' ') || (tempraw[ii] == 0x27)) ii++;

        i = ii;
        int c = 0;
        while (isalnum((unsigned char)tempraw[ii]) || tempraw[ii] == '.' || tempraw[ii] == '_') {
          ii++;
          c++;
        }

        if (c < 2) {
          if (rf == 1) file_ardu = "arduino"; // Default filename
          else if (rf == 2) device = "USB0";  // Default Порт
          break;
        }

        char otttp[c + 1];
        ii = i;
        c = 0;
        while (isalnum((unsigned char)tempraw[ii]) || tempraw[ii] == '.' || tempraw[ii] == '_') {
          otttp[c] = tempraw[ii];
          ii++;
          c++;
        }
        otttp[c] = '\0';

        if (rf == 0) speedBaudRate = atoi(otttp);
        else if (rf == 1) file_ardu = strdup(otttp);
        else if (rf == 2) device = strdup(otttp);

        break;
      }
    }
    usleep(2);
  }
}