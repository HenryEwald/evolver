// Piped to bin/evolver on a generated 17 (gap energy) datafile after
//   read "polishblock.cmd"   (the declarations and the two procedures cut
//                             from a polished generated file, author ids removed)
check_increase off
printf "BEFORE guard %g\n", 0+check_increase;
fluid_hessian_polish();
printf "AFTER_ERR polish %g active %g guard_now %g last_error %g\n", gui_polish_state, gui_polish_active, 0+check_increase, last_error;
fluid_hessian_restore();
printf "RESTORED active %g guard_now %g\n", gui_polish_active, 0+check_increase;
q
q
