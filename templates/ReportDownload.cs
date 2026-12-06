using Abp.Domain.Entities.Auditing;
using System;
using System.Collections.Generic;
using System.ComponentModel.DataAnnotations;
using System.Linq;
using System.Text;
using System.Threading.Tasks;

namespace RhyolitePos.Models
{
    public class ReportDownload : FullAuditedEntity<Guid>, Abp.Domain.Entities.IMustHaveTenant
    {
        [MaxLength(50)]
        public string Name { get; set; }
        [MaxLength(20)]
        public string ReportKey { get; set; }
        [MaxLength(200)]
        public string ReportOptions { get; set; }
        public DateTime Date { get; set; }
        [MaxLength(100)]
        public string RequestedBy { get; set; }
        [MaxLength(10)]
        public string Status { get; set; }
        public int TenantId { get; set; }
        [MaxLength(10)]
        public string AccountSource { get; set; }
        [MaxLength(150)]
        public string ReportFilePath { get; set; }
    }
}
