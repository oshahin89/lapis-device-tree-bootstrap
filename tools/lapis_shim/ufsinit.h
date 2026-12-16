#ifndef LAPIS_UFSINIT_H
#define LAPIS_UFSINIT_H

/* Bring the UFS host up and initialise the device so the SWEET xnu driver
 * can adopt it. Returns 0 on success, or a reason string. */
const char *ufs_bring_up(void);

/* Switch the link to FAST mode (HS, rate B) at the best common gear. Call
 * after ufs_bring_up(). Returns 0 on success, or a reason string. */
const char *ufs_set_hs(unsigned int *gear, unsigned int *lanes);

#endif
/* Run and leave a TEST UNIT READY of LUN 0 in slot 0 (for the hakios kernel's ufshc); its OCS. */
int ufs_park_tur(void);
