import { createSignal, onMount, Show, type Component } from 'solid-js';
import { t } from '../i18n';
import { fetchFileContent, saveFileContent } from '../api/client';
import { FLASHER_PAGE_URL } from '../constants/externalLinks';
import { TabShell } from '../components/layout/TabShell';
import { PageHeader } from '../components/ui/PageHeader';
import { StaticConfigBlock } from '../components/ui/ConfigBlocks';
import { Button } from '../components/ui/Button';
import { SelectInput } from '../components/ui/FormField';
import { RestartConfirmModal } from '../components/system/RestartConfirmModal';
import { appStatus, reloadStatus } from '../state/config';
import { pushToast } from '../state/toast';

const InfoRow: Component<{ label: string; value?: string; mono?: boolean }> = (props) => {
  const none = t('sysInfoNone') as string;
  return (
    <div class="flex items-center justify-between py-2 px-3 rounded-[var(--radius-sm)] bg-white/[0.02] border border-transparent hover:border-[var(--color-border-subtle)] gap-3">
      <span class="text-[0.78rem] uppercase tracking-wider text-[var(--color-text-muted)] font-semibold">
        {props.label}
      </span>
      <span
        class={[
          'text-[0.88rem] text-[var(--color-text-primary)] text-right break-all',
          props.mono ? 'font-mono' : '',
        ].join(' ')}
      >
        {props.value || none}
      </span>
    </div>
  );
};

const DIAL_STYLE_FILE = '/static/ui_style.txt';
const ORIENTATION_FILE = '/static/ui_orientation.txt';
type DialStyle =
  | 'style1'
  | 'style2'
  | 'style3'
  | 'style4'
  | 'style5'
  | 'style6'
  | 'style7'
  | 'style8'
  | 'style9'
  | 'style10'
  | 'flip1'
  | 'flip2'
  | 'face4'
  | 'classic';
type ScreenOrientation = 'normal' | 'reverse';

function dialFromFile(content: string): DialStyle {
  for (let n = 10; n >= 1; n -= 1) {
    if (content.includes(`style${n}`)) {
      return `style${n}` as DialStyle;
    }
  }
  if (content.includes('face4')) return 'face4';
  if (content.includes('flip2')) return 'flip2';
  if (content.includes('flip1')) return 'flip1';
  return 'classic';
}

export const StatusPage: Component<{ onRestartRequest: () => void }> = (props) => {
  const [confirmOpen, setConfirmOpen] = createSignal(false);
  const [dial, setDial] = createSignal<DialStyle>('flip1');
  const [savedDial, setSavedDial] = createSignal<DialStyle>('flip1');
  const [dialLoading, setDialLoading] = createSignal(true);
  const [dialSaving, setDialSaving] = createSignal(false);
  const [orientation, setOrientation] = createSignal<ScreenOrientation>('normal');
  const [savedOrientation, setSavedOrientation] = createSignal<ScreenOrientation>('normal');
  const [orientationLoading, setOrientationLoading] = createSignal(true);
  const [orientationSaving, setOrientationSaving] = createSignal(false);

  onMount(async () => {
    try {
      const [file, orientationFile] = await Promise.all([
        fetchFileContent(DIAL_STYLE_FILE, { allowMissing: true }),
        fetchFileContent(ORIENTATION_FILE, { allowMissing: true }),
      ]);
      const value = dialFromFile(file.content);
      setDial(value);
      setSavedDial(value);
      const orientationValue: ScreenOrientation = orientationFile.content.includes('180')
        ? 'reverse'
        : 'normal';
      setOrientation(orientationValue);
      setSavedOrientation(orientationValue);
    } catch (err) {
      pushToast((err as Error).message, 'error');
    } finally {
      setDialLoading(false);
      setOrientationLoading(false);
    }
  });

  const applyDial = async () => {
    setDialSaving(true);
    try {
      await saveFileContent(DIAL_STYLE_FILE, dial());
      setSavedDial(dial());
      pushToast(t('dialSaved') as string, 'success');
      setConfirmOpen(true);
    } catch (err) {
      pushToast((err as Error).message, 'error');
    } finally {
      setDialSaving(false);
    }
  };

  const applyOrientation = async () => {
    setOrientationSaving(true);
    try {
      await saveFileContent(ORIENTATION_FILE, orientation() === 'reverse' ? '180' : '0');
      setSavedOrientation(orientation());
      pushToast(t('orientationSaved') as string, 'success');
      setConfirmOpen(true);
    } catch (err) {
      pushToast((err as Error).message, 'error');
    } finally {
      setOrientationSaving(false);
    }
  };

  const reload = async () => {
    try {
      await reloadStatus();
      pushToast(t('sysInfoReload') as string, 'success');
    } catch (err) {
      pushToast((err as Error).message, 'error');
    }
  };

  return (
    <TabShell>
      <PageHeader
        title={t('navStatus') as string}
        description={t('pageSubtitle') as string}
        actions={
          <>
            <Button size="sm" variant="secondary" onClick={reload}>
              {t('sysInfoReload')}
            </Button>
            <Button size="sm" variant="secondary" onClick={() => setConfirmOpen(true)}>
              {t('sysInfoRestart')}
            </Button>
          </>
        }
      />
      <div class="divide-y divide-[var(--color-border-subtle)] mt-2">
        <StaticConfigBlock title={t('sectionStatusNetwork') as string}>
          <div class="grid gap-2 sm:grid-cols-2 pt-2">
            <InfoRow
              label={t('sysInfoWifi') as string}
              value={
                appStatus()?.wifi_connected
                  ? (t('statusOnline') as string)
                  : appStatus()?.ap_active
                    ? (t('statusApActive') as string)
                    : (t('statusOffline') as string)
              }
            />
            <InfoRow label={t('sysInfoIp') as string} value={appStatus()?.ip} mono />
            <InfoRow label={t('sysInfoMode') as string} value={appStatus()?.wifi_mode} mono />
            <InfoRow label={t('sysInfoApSsid') as string} value={appStatus()?.ap_ssid} mono />
            <InfoRow label={t('sysInfoApIp') as string} value={appStatus()?.ap_ip} mono />
          </div>
        </StaticConfigBlock>
        <StaticConfigBlock title={t('sectionStatusStorage') as string}>
          <div class="grid gap-2 sm:grid-cols-2 pt-2">
            <InfoRow
              label={t('sysInfoStorage') as string}
              value={appStatus()?.storage_base_path}
              mono
            />
          </div>
        </StaticConfigBlock>
        <StaticConfigBlock title={t('sectionDisplay') as string}>
          <div class="grid gap-3 sm:grid-cols-2 pt-2 sm:items-end">
            <SelectInput
              label={t('dialLabel') as string}
              hint={t('dialHint') as string}
              value={dial()}
              disabled={dialLoading() || dialSaving()}
              onInput={(event) => setDial(event.currentTarget.value as DialStyle)}
            >
              <option value="style1">{t('dialStyle1') as string}</option>
              <option value="style2">{t('dialStyle2') as string}</option>
              <option value="style3">{t('dialStyle3') as string}</option>
              <option value="style4">{t('dialStyle4') as string}</option>
              <option value="style5">{t('dialStyle5') as string}</option>
              <option value="style6">{t('dialStyle6') as string}</option>
              <option value="style7">{t('dialStyle7') as string}</option>
              <option value="style8">{t('dialStyle8') as string}</option>
              <option value="style9">{t('dialStyle9') as string}</option>
              <option value="style10">{t('dialStyle10') as string}</option>
              <option value="flip1">{t('dialFlip1') as string}</option>
              <option value="flip2">{t('dialFlip2') as string}</option>
              <option value="face4">{t('dialFace4') as string}</option>
              <option value="classic">{t('dialClassic') as string}</option>
            </SelectInput>
            <div class="flex items-center gap-3 pb-1">
              <Button
                size="sm"
                variant="secondary"
                disabled={dialLoading() || dialSaving() || dial() === savedDial()}
                onClick={() => void applyDial()}
              >
                {dialSaving() ? (t('dialSaving') as string) : (t('dialApply') as string)}
              </Button>
              <Show when={dial() !== savedDial()}>
                <span class="text-[0.72rem] text-[var(--color-text-muted)]">
                  {t('dialPending') as string}
                </span>
              </Show>
            </div>
          </div>
          <div class="grid gap-3 sm:grid-cols-2 pt-3 sm:items-end">
            <SelectInput
              label={t('orientationLabel') as string}
              hint={t('orientationHint') as string}
              value={orientation()}
              disabled={orientationLoading() || orientationSaving()}
              onInput={(event) =>
                setOrientation(event.currentTarget.value as ScreenOrientation)
              }
            >
              <option value="normal">{t('orientationNormal') as string}</option>
              <option value="reverse">{t('orientationReverse') as string}</option>
            </SelectInput>
            <div class="flex items-center gap-3 pb-1">
              <Button
                size="sm"
                variant="secondary"
                disabled={
                  orientationLoading() ||
                  orientationSaving() ||
                  orientation() === savedOrientation()
                }
                onClick={() => void applyOrientation()}
              >
                {orientationSaving() ? (t('dialSaving') as string) : (t('dialApply') as string)}
              </Button>
              <Show when={orientation() !== savedOrientation()}>
                <span class="text-[0.72rem] text-[var(--color-text-muted)]">
                  {t('dialPending') as string}
                </span>
              </Show>
            </div>
          </div>
        </StaticConfigBlock>
        <StaticConfigBlock title={t('sectionFirmware') as string}>
          <div class="grid gap-3 sm:grid-cols-2 pt-2 sm:items-center">
            <p class="text-[0.82rem] leading-relaxed text-[var(--color-text-secondary)]">
              {t('firmwareHint') as string}
            </p>
            <div class="sm:justify-self-end">
              <Button
                size="sm"
                onClick={() =>
                  window.open(FLASHER_PAGE_URL, '_blank', 'noopener,noreferrer')
                }
              >
                {t('firmwareOpen') as string}
              </Button>
            </div>
          </div>
        </StaticConfigBlock>
      </div>
      <RestartConfirmModal
        open={confirmOpen()}
        onClose={() => setConfirmOpen(false)}
        onConfirm={() => {
          setConfirmOpen(false);
          props.onRestartRequest();
        }}
      />
    </TabShell>
  );
};
