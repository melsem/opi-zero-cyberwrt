/* -------------------------------------------------------------------------
 * 3. ФАЙЛ: edit_file.h (Атомарне оновлення файлу без порожніх пауз)
 * ------------------------------------------------------------------------- */
void edit_file() {
  char tmpPath[140];
  sprintf(tmpPath, "%s.tmp", folderFile_ardu);
  FILE *f = fopen(tmpPath, "w");
  if (f != NULL) {
    fprintf(f, "%s\n", bRead);
    fclose(f);
    rename(tmpPath, folderFile_ardu);
  }
}
