"""Adapt the existing CubeMX configuration to this lab's declared peripherals."""
from pathlib import Path
root = Path(__file__).resolve().parents[1]
path = root/'1103_UART_Mobile_Web.ioc'
entries = {}
for line in path.read_text(encoding='utf-8-sig').splitlines():
    if '=' in line:
        key,value=line.split('=',1)
        entries[key]=value
entries.update({
 'ProjectManager.ProjectName':'1103_UART_Mobile_Web',
 'ProjectManager.ProjectFileName':'1103_UART_Mobile_Web.ioc',
 'ProjectManager.ProjectPath':str(root),
 'RCC.HSE_VALUE':'8000000','RCC.PLLM':'8',
 'RCC.RTCHSEDivFreq_Value':'4000000',
 'FSMC.WriteOperation4':'FSMC_WRITE_OPERATION_ENABLE',
 'FSMC.ExtendedMode4':'FSMC_EXTENDED_MODE_ENABLE',
 'FSMC.DataSetupTime4':'60',
 'USART1.IPParameters':'VirtualMode,BaudRate',
 'USART1.VirtualMode':'VM_ASYNC','USART1.BaudRate':'115200',
 'PA9.Mode':'Asynchronous','PA9.Signal':'USART1_TX',
 'PA10.Mode':'Asynchronous','PA10.Signal':'USART1_RX',
 'PC13.Signal':'GPIO_Input','PC13.GPIO_Label':'DHT11_DYNAMIC',
 'TIM6.IPParameters':'Prescaler,Period','TIM6.Prescaler':'8399','TIM6.Period':'9999',
 'TIM7.IPParameters':'Prescaler,Period','TIM7.Prescaler':'83','TIM7.Period':'999',
 'VP_TIM6_VS_ClockSourceINT.Mode':'Enable_Timer','VP_TIM6_VS_ClockSourceINT.Signal':'TIM6_VS_ClockSourceINT',
 'VP_TIM7_VS_ClockSourceINT.Mode':'Enable_Timer','VP_TIM7_VS_ClockSourceINT.Signal':'TIM7_VS_ClockSourceINT',
})
entries['FSMC.IPParameters'] += ',WriteOperation4,ExtendedMode4,DataSetupTime4'
for i in range(3):
    entries[f'PE{i}.Signal']='GPIO_Input'
    entries[f'PE{i}.GPIOParameters']='GPIO_PuPd,GPIO_Label'
    entries[f'PE{i}.GPIO_PuPd']='GPIO_PULLUP'
    entries[f'PE{i}.GPIO_Label']=['KEY_HOUR','KEY_MINUTE','KEY_SECOND'][i]
for irq, priority in [('USART1_IRQn',5),('TIM6_DAC_IRQn',6),('TIM7_IRQn',6),('EXTI15_10_IRQn',1)]:
    entries['NVIC.'+irq]=f'true\\:{priority}\\:0\\:false\\:false\\:true\\:true\\:true\\:true'
ips=['FSMC','NVIC','RCC','SYS','USART1','TIM6','TIM7']
pins=[entries[f'Mcu.Pin{i}'] for i in range(int(entries['Mcu.PinsNb']))]
pins+=['PA9','PA10','PC13','PE0','PE1','PE2','VP_TIM6_VS_ClockSourceINT','VP_TIM7_VS_ClockSourceINT']
for i,ip in enumerate(ips):entries[f'Mcu.IP{i}']=ip
entries['Mcu.IPNb']=str(len(ips))
for i,pin in enumerate(pins):entries[f'Mcu.Pin{i}']=pin
entries['Mcu.PinsNb']=str(len(pins))
path.write_text('#MicroXplorer Configuration settings - do not modify\n'+'\n'.join(f'{k}={v}' for k,v in sorted(entries.items()))+'\n',encoding='utf-8')
for name in ['.project','.cproject']:
    p=root/name
    p.write_text(p.read_text().replace('LCD_Comm','1103_UART_Mobile_Web'),encoding='utf-8')
