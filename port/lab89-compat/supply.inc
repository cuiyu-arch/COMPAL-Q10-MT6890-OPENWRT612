/* Normal profile only. TS open is ambiguous, including on battery boards.
 * An unknown sensor may use the external input only with CHG_EN disabled.
 * Never enable charging, PE, or OTG in that state. Serialised by q->lock. */
static bool supply_only_ok(struct q10_power *q)
{
 int ctrl=rd(q,2);
 return q->input_only && ctrl>=0 && (ctrl&3)==2 &&
        !q->cv_fault && !q->limit_fault && !q->limits &&
        !q->error && !q->adc_error && q->regn>0 &&
        q->status==POWER_SUPPLY_STATUS_NOT_CHARGING &&
        q->ibat==0 && q->junction>=0 && q->junction<=600;
}

static int prepare_input_only(struct q10_power *q)
{
 if(q->input_only)return supply_only_ok(q)?0:-EAGAIN;
 if(q->absent_count<2 || q->ts_raw<=256 || q->ts_raw>400 ||
    q->presence>=0 || q->requested || q->raw!=4 || mode==2 ||
    !fast || (!q->ready && !q->early_auto) || q->manual ||
    q->limits || q->limit_fault || q->cv_fault || q->ref_fault ||
    q->junction<0 || q->junction>600 || q->error || q->adc_error ||
    q->regn<=0 || q->vbus<4500000 || q->vbus>5500000 ||
    !fast_input(q) || atomic_read(&q->edges))return -EAGAIN;
 int dp=rd(q,0x13);
 if(dp<0 || (dp&7)!=4)return -EAGAIN;
 /* Leave other fields alone. Even a failed readback must not allow
  * policy_work or shutdown to reenable a cell with no valid temperature. */
 q->input_only=true;
 q->held=false;
 q->verify=0;
 q->sampled=0;
 if(cell_field(q,2,1,0))return -EIO;
 log_step(q,"input-only",0);
 return -EAGAIN; /* require a new ADC frame after disabling charging */
}
