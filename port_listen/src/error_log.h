/* -------------------------------------------------------------------------
 * 4. ФАЙЛ: error_log.h (Без exit(0) при тимчасових помилках читання)
 * ------------------------------------------------------------------------- */
void error_log(char *err)
{
  time_t t;
  time(&t);
  FILE *f;
  f = fopen("/tmp/Error_log_port_listen", "a");
  if (f != NULL) {
    fprintf(f, "%s. == %s", err, ctime(&t));
    fclose(f);
  }
}
