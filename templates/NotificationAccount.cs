using Abp.Domain.Entities.Auditing;
using System;
using System.Collections.Generic;
using System.ComponentModel.DataAnnotations;
using System.ComponentModel.DataAnnotations.Schema;
using System.Linq;
using System.Text;
using System.Threading.Tasks;

namespace RhyolitePos.Models
{
    public class NotificationAccount : FullAuditedEntity<Guid>, Abp.Domain.Entities.IMustHaveTenant
    {
       
        [MaxLength(80)]
        public string Alias { get; set; }
        [MaxLength(50)]
        public string Email { get; set; }
        public bool IsActive { get; set; }
        [MaxLength(50)]
        public string DisplayName { get; set; }
        [MaxLength(50)]
        public string Host { get; set; }
        public int Port { get; set; }
        [MaxLength(50)]
        public string Username { get; set; }
        [MaxLength(50)]
        public string Password { get; set; }
        public bool EnableSsl { get; set; }
        [Column(TypeName = "jsonb")] public List<string> Scopes { get; set; }
        
        public bool IsEmailAccountActive { get; set; }
        
        public bool IsTelegramAccountActive { get; set; }
        
        public bool IsWhatsAppAccountActive { get; set; }
        
        [MaxLength(100)]
        public string Channel { get; set; } //email, sms, telegram, whatsapp
        
        //Telegram fields
        [MaxLength(150)]
        public string TelegramBotToken { get; set; }
        
        //Whatsapp fields
        [MaxLength(15)]
        public string WhatsAppNumber { get; set; }
    
        [Column(TypeName = "jsonb")] public List<string> RecipientList { get; set; }
    
        public int TenantId { get; set; }
        
    }
}
